//! Aynı HTTP/1.1 işleyicisini normalde TCP ile, port bağlama kısıtlıysa Unix soket çiftiyle sınar.
#[allow(dead_code)]
#[path = "../src/bin/canli.rs"]
mod canli;
use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::thread;
use std::time::{Duration, Instant};

enum Tasima {
    Tcp(TcpListener),
    #[cfg(unix)]
    Cift,
}
impl Tasima {
    fn ac() -> Self {
        match TcpListener::bind(("127.0.0.1", 0)) {
            Ok(l) => {
                let addr = l.local_addr().unwrap();
                // Sandbox ortamında bind başarılı olup connect PermissionDenied verebilir;
                // önceden kısa bir bağlantı yoklaması yapıp kilitlenmeyi önle.
                match TcpStream::connect_timeout(&addr, Duration::from_millis(500)) {
                    Ok(probe) => {
                        drop(probe);
                        drop(l);
                        let fresh = TcpListener::bind(("127.0.0.1", 0)).unwrap();
                        Self::Tcp(fresh)
                    }
                    #[cfg(unix)]
                    Err(e) if e.kind() == std::io::ErrorKind::PermissionDenied => {
                        eprintln!("TCP connect reddedildi, HTTP testi Unix soket çiftinde");
                        Self::Cift
                    }
                    Err(e) => panic!("TCP connect: {e}"),
                }
            }
            #[cfg(unix)]
            Err(e) if e.kind() == std::io::ErrorKind::PermissionDenied => {
                eprintln!("TCP bind reddedildi, HTTP testi Unix soket çiftinde");
                Self::Cift
            }
            Err(e) => panic!("TCP: {e}"),
        }
    }
    fn http(&self, api: &canli::Api, path: &str, body: Option<&str>) -> String {
        String::from_utf8(self.raw(api, path, body)).unwrap()
    }
    fn raw(&self, api: &canli::Api, path: &str, body: Option<&str>) -> Vec<u8> {
        let method = if body.is_some() { "POST" } else { "GET" };
        let data = body.unwrap_or_default();
        let req=format!("{method} {path} HTTP/1.1\r\nHost: localhost\r\nContent-Type: application/json\r\nContent-Length: {}\r\n\r\n{data}",data.len());
        fn oku(mut client: impl Read + Write, req: &str) -> Vec<u8> {
            client.write_all(req.as_bytes()).unwrap();
            let mut resp = Vec::new();
            client.read_to_end(&mut resp).unwrap();
            resp
        }
        let io_timeout = Some(Duration::from_secs(5));
        thread::scope(|s| match self {
            Self::Tcp(l) => {
                let addr = l.local_addr().unwrap();
                let server = s.spawn(move || {
                    let (stream, _) = l.accept().unwrap();
                    let _ = stream.set_read_timeout(io_timeout);
                    let _ = stream.set_write_timeout(io_timeout);
                    canli::istek(stream, api).unwrap();
                });
                let client = TcpStream::connect_timeout(&addr, Duration::from_secs(2)).unwrap();
                let _ = client.set_read_timeout(io_timeout);
                let _ = client.set_write_timeout(io_timeout);
                let resp = oku(client, &req);
                server.join().unwrap();
                resp
            }
            #[cfg(unix)]
            Self::Cift => {
                let (a, b) = std::os::unix::net::UnixStream::pair().unwrap();
                let _ = a.set_read_timeout(io_timeout);
                let _ = a.set_write_timeout(io_timeout);
                let _ = b.set_read_timeout(io_timeout);
                let _ = b.set_write_timeout(io_timeout);
                let server = s.spawn(move || canli::istek(a, api).unwrap());
                let resp = oku(b, &req);
                server.join().unwrap();
                resp
            }
        })
    }
}

/// Test herhangi bir yerde panic! etse bile arka plan kart işçisini temizce kapatır.
struct WorkerGuard(Option<canli::Api>, Option<thread::JoinHandle<()>>);

impl WorkerGuard {
    fn baslat(elf: Vec<u8>) -> Self {
        let (api, worker) = canli::baslat(elf);
        Self(Some(api), Some(worker))
    }
    fn api(&self) -> &canli::Api {
        self.0.as_ref().expect("WorkerGuard kapalı")
    }
    fn kapat(mut self) {
        drop(self.0.take());
        if let Some(worker) = self.1.take() {
            worker.join().unwrap();
        }
    }
}

impl Drop for WorkerGuard {
    fn drop(&mut self) {
        drop(self.0.take());
        if let Some(worker) = self.1.take() {
            let _ = worker.join();
        }
    }
}

#[test]
fn http_elf_hid_ve_kapanis() {
    let wire = Tasima::ac();
    let elf = std::env::var("KLAVYE_ELF").unwrap_or_else(|_| canli::ELF.into());
    let guard = WorkerGuard::baslat(std::fs::read(elf).unwrap());
    let api = guard.api();
    let wait = |needle: &str| {
        let start = Instant::now();
        loop {
            let r = wire.http(api, "/durum", None);
            assert!(r.starts_with("HTTP/1.1 200"));
            if r.contains(needle) {
                return r;
            }
            assert!(start.elapsed() < Duration::from_secs(20), "{needle}: {r}");
            thread::sleep(Duration::from_millis(40));
        }
    };
    let post = |s: &str| {
        assert!(wire
            .http(api, "/komut", Some(s))
            .starts_with("HTTP/1.1 202"))
    };
    // REST_CAL bitmeden basılan tuş kalibrasyonun parçası olur.
    wait("REST_CAL N=16");
    wait("\"usb_tanindi\":true");
    {
        let start_rgb = Instant::now();
        let kare_sayisi: u64 = loop {
            let r = wire.http(api, "/durum", None);
            assert!(r.starts_with("HTTP/1.1 200"));
            if let Some(after) = r.split("\"kare\":").nth(1) {
                if let Some(num_str) = after.split(',').next() {
                    if let Ok(kare) = num_str.parse::<u64>() {
                        if kare >= 1 {
                            assert!(
                                r.contains("\"pencere_disi\":0"),
                                "NeoPixel zamanlama hatasi: {r}"
                            );
                            println!("Canli NeoPixel kare sayisi: {kare}");
                            break kare;
                        }
                    }
                }
            }
            assert!(
                start_rgb.elapsed() < Duration::from_secs(20),
                "NeoPixel karesi gelmedi: {r}"
            );
            thread::sleep(Duration::from_millis(40));
        };
        assert!(kare_sayisi >= 1);
    }
    post(r#"{"mm":3.9,"tus":0}"#);
    let pressed = wait("\"hid\":[5]");
    assert!(pressed.contains("\"metin\":\"b\"") && pressed.contains("\"ktm\":[true"));
    post(r#"{"tus":0,"mm":0}"#);
    wait("\"hid\":[]");
    post(r#"{"mm":3.9,"tus":1}"#);
    let mx3 = wait("\"hid\":[4]");
    assert!(mx3.contains("\"ktm\":[false, true"));
    post(r#"{"tus":1,"mm":0}"#);
    let released = wait("\"hid\":[]");
    assert!(released.contains("\"metin\":\"ba\""));
    let start = Instant::now();
    fn zaman(r: &str) -> u64 {
        r.split("\"zaman_us\":")
            .nth(1)
            .unwrap()
            .split(',')
            .next()
            .unwrap()
            .parse()
            .unwrap()
    }
    thread::sleep(Duration::from_secs(3));
    let elapsed = zaman(&wire.http(api, "/durum", None)) - zaman(&released);
    println!(
        "Ölçüm: {elapsed} µs / {:.3} s = {:.4}×",
        start.elapsed().as_secs_f64(),
        elapsed as f64 / 1e6 / start.elapsed().as_secs_f64()
    );
    for s in [
        r#"{"tus":12,"mm":1}"#,
        r#"{"pil":NaN}"#,
        r#"{"layer_btn":1}"#,
        r#"{"mm":.2,"tus":1}"#,
    ] {
        assert!(wire
            .http(api, "/komut", Some(s))
            .starts_with("HTTP/1.1 400"));
    }
    post(r#"{"usb":false}"#);
    wait("\"usb_tanindi\":false");
    post(r#"{"usb":true}"#);
    wait("\"usb_tanindi\":true");
    post(r#"{"pil":3500}"#);
    post(r#"{"enc":1}"#);
    post(r#"{"layer_btn":true}"#);
    post(r#"{"enc_btn":true}"#);
    let s = wait("\"enc_btn\":true");
    assert!(s.contains("\"layer_btn\":true") && s.contains("\"pil_mv\":3500"));
    post(r#"{"reset":true}"#);
    wait("\"metin\":\"\"");
    assert!(wire.http(api, "/", None).contains("<title>Macropad v2"));
    assert!(wire
        .http(api, "/scene.js", None)
        .starts_with("HTTP/1.1 200"));
    for name in ["kart_hafif.glb", "kart.glb"] {
        let path = format!("model/{name}");
        let full = std::path::Path::new(canli::WEB).join(&path);
        if name == "kart.glb" && !full.exists() {
            continue;
        }
        let bytes = wire.raw(api, &format!("/{path}"), None);
        let end = bytes.windows(4).position(|w| w == b"\r\n\r\n").unwrap();
        let headers = std::str::from_utf8(&bytes[..end]).unwrap();
        assert!(headers.starts_with("HTTP/1.1 200") && headers.contains("model/gltf-binary"));
        let file = std::fs::read(full).unwrap();
        assert!(bytes[end + 4..] == file);
    }
    guard.kapat();
}
