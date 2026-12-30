#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"

// Seeed XIAO ESP32-S3: D0..D10; USB Serial/JTAG kullanılır.
static const gpio_num_t mux[] = {1,2,3,4};
#define DIG 5
#define ANA_EN 6
#define DIG_EN 43
#define CS 44
#define SCK 7
#define MISO 8
#define MOSI 9
static spi_device_handle_t adc;
static volatile int avg=1, fast=-1, zero_req=0, ana=1, dig=1;
static float zero[16];
static void select_mux(int ch) { for(int i=0;i<4;i++) gpio_set_level(mux[i],(ch>>i)&1); esp_rom_delay_us(3); }
static int read_adc(int ch) {
    spi_transaction_t t={.length=24,.flags=SPI_TRANS_USE_TXDATA|SPI_TRANS_USE_RXDATA};
    t.tx_data[0]=1; t.tx_data[1]= ch ? 0xe0 : 0xa0;
    ESP_ERROR_CHECK(spi_device_polling_transmit(adc,&t));
    return ((t.rx_data[1]&15)<<8)|t.rx_data[2];
}
static void commands(void *arg) {
    char b[64]; int n=0;
    for(;;) { int c=getchar(); if(c==EOF){vTaskDelay(pdMS_TO_TICKS(10));continue;}
        if(c=='\n'||c=='\r'){b[n]=0; int x;
            if(sscanf(b,"N %d",&x)==1 && x>=1 && x<=16) avg=x;
            else if(sscanf(b,"H %d",&x)==1 && x>=0 && x<16) fast=x;
            else if(!strcmp(b,"A")) fast=-1;
            else if(!strcmp(b,"ZERO")) zero_req=1;
            else if(sscanf(b,"ANA %d",&x)==1 && (x==0||x==1)) ana=x;
            else if(sscanf(b,"DIG %d",&x)==1 && (x==0||x==1)) dig=x;
            n=0;
        } else if(n<63) b[n++]=c;
    }
}
void app_main(void) {
    setvbuf(stdout,NULL,_IONBF,0);
    gpio_config_t o={.pin_bit_mask=(1ULL<<1)|(1ULL<<2)|(1ULL<<3)|(1ULL<<4)|(1ULL<<ANA_EN)|(1ULL<<DIG_EN),.mode=GPIO_MODE_OUTPUT};
    gpio_config(&o); gpio_set_level(ANA_EN,1); gpio_set_level(DIG_EN,1);
    gpio_config_t in={.pin_bit_mask=1ULL<<DIG,.mode=GPIO_MODE_INPUT}; gpio_config(&in);
    spi_bus_config_t bus={.mosi_io_num=MOSI,.miso_io_num=MISO,.sclk_io_num=SCK,.quadwp_io_num=-1,.quadhd_io_num=-1,.max_transfer_sz=3};
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_DISABLED));
    spi_device_interface_config_t dev={.clock_speed_hz=800000,.mode=0,.spics_io_num=CS,.queue_size=1};
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST,&dev,&adc));
    for(int i=0;i<16;i++) zero[i]=2048;
    gpio_set_level(ANA_EN,0); gpio_set_level(DIG_EN,0); vTaskDelay(pdMS_TO_TICKS(100));
    xTaskCreate(commands,"commands",3072,NULL,3,NULL);
    int prev[16]; for(int i=0;i<16;i++) prev[i]=-1;
    int oldfast=-2, oldana=1, olddig=1; int64_t next=esp_timer_get_time(), vcc_time=0; unsigned long seq=0, cycles=0;
    printf("I,ready; zero nominal until ZERO\n");
    for(;;) {
        int a=ana,d=dig; gpio_set_level(ANA_EN,!a); gpio_set_level(DIG_EN,!d);
        if(a!=oldana || d!=olddig){for(int i=0;i<16;i++)prev[i]=-1; oldana=a;olddig=d;vTaskDelay(pdMS_TO_TICKS(20));}
        if(!a||!d){vTaskDelay(pdMS_TO_TICKS(20));continue;}
        if(zero_req){ zero_req=0; for(int ch=0;ch<16;ch++){select_mux(ch); (void)read_adc(0); unsigned sum=0; for(int i=0;i<32;i++)sum+=read_adc(0); zero[ch]=sum/32.0f;prev[ch]=-1;} printf("I,zero complete\n"); }
        int f=fast;
        if(f!=oldfast){if(f>=0){select_mux(f);(void)read_adc(0);} for(int i=0;i<16;i++)prev[i]=-1;oldfast=f;next=esp_timer_get_time();}
        if(esp_timer_get_time()-vcc_time>1000000){int v=read_adc(1); printf("V,%lld,%d\n",(long long)esp_timer_get_time(),v);vcc_time=esp_timer_get_time();}
        int start=f<0?0:f, end=f<0?16:f+1; float vals[16]; int ds[16]; int64_t ts[16];
        for(int ch=start;ch<end;ch++){
            if(f<0){select_mux(ch);(void)read_adc(0);} int n=avg; unsigned sum=0; int state=gpio_get_level(DIG); int64_t t=esp_timer_get_time();
            for(int k=0;k<n;k++)sum+=read_adc(0);
            float mt=((float)sum/n-zero[ch])*3300.0f/4096.0f/7.5f;
            vals[ch]=mt;ds[ch]=state;ts[ch]=t;
            if(prev[ch]>=0 && prev[ch]!=state) printf("E,%lld,%d,%d,%.3f\n",(long long)t,ch,state,mt);
            prev[ch]=state;
        }
        if(f>=0) printf("H,%lld,%d,%.3f,%d\n",(long long)ts[f],f,vals[f],ds[f]);
        else {printf("A,%lu",seq++);for(int ch=0;ch<16;ch++)printf(",%lld,%.3f,%d",(long long)ts[ch],vals[ch],ds[ch]);puts("");}
        next += f<0 ? 6000 : 500;
        int64_t now=esp_timer_get_time(); if(next<now)next=now; while(esp_timer_get_time()<next) { }
        if((++cycles%256)==0) vTaskDelay(1);
    }
}
