use macropad_sim::ws2812::Ws2812;

fn gonder(d: &mut Ws2812, t: &mut u64, baytlar: &[u8], guc: bool) {
    for byte in baytlar {
        for b in (0..8).rev() {
            d.izle(*t, true, guc);
            let high = if byte & (1 << b) == 0 { 300 } else { 600 };
            d.izle(*t + high, false, guc);
            *t += 1250;
        }
    }
}

#[test]
fn grb_zinciri_latch_ve_besleme() {
    let mut d = Ws2812::default();
    let mut t = 1000;
    d.izle(0, false, true);
    for i in 0..12 {
        gonder(&mut d, &mut t, &[i, 255-i, i * 13], true);
    }
    // Son bit 1: son düşen kenar t - 650 ns.
    let son = t - 650;
    d.izle(son + 79_999, false, true);
    assert_eq!(d.kare, 0);
    d.izle(son + 80_000, false, true);
    d.izle(son + 90_000, false, true);
    assert_eq!((d.kare,d.pencere_disi),(1,0));
    for i in 0..12u8 {
        assert_eq!(d.renkler[i as usize], [255-i,i,i*13]);
    }
    t += 100_000;
    d.izle(t, false, false);
    gonder(&mut d,&mut t,&[255;36],false);
    d.izle(t+100_000,false,true);
    assert_eq!(d.kare,1);
    assert_eq!(d.renkler,[[0;3];12]);
}

#[test]
fn bozuk_ve_yarim_kare_onceki_rengi_korur() {
    let mut d = Ws2812::default();
    let mut t = 100;
    d.izle(0,false,true);
    gonder(&mut d,&mut t,&[255,1,2],true);
    t += 80_000;
    // Reset aralığından sonraki ilk yükselişte de önceki kare yayımlanır.
    d.izle(t,true,true);
    d.izle(t+1000,false,true);
    d.izle(t+82_000,false,true);
    t += 90_000;
    gonder(&mut d,&mut t,&[20],true);
    d.izle(t+80_000,false,true);
    assert_eq!((d.kare,d.pencere_disi),(1,1));
    assert_eq!(d.renkler[0],[1,255,2]);
}
