// serde_json twin of the C++ harness: same structs, same timing loop (20 warmup, >=50 samples and >=1.5 s, median)
mod types;
use serde::{de::DeserializeOwned, Deserialize, Serialize};
use std::hint::black_box;
use std::time::{Duration, Instant};
use types::*;

fn bench<F: FnMut()>(mut f: F) -> (f64, f64) {
    for _ in 0..20 { f(); }
    let mut t = Vec::new();
    let start = Instant::now();
    while t.len() < 50 || start.elapsed() < Duration::from_millis(1500) {
        let a = Instant::now();
        f();
        t.push(a.elapsed().as_secs_f64() * 1e6);
    }
    t.sort_by(|a, b| a.partial_cmp(b).unwrap());
    (t[0], t[t.len() / 2])
}

fn run_doc<T: DeserializeOwned + Serialize + PartialEq>(doc: &str, file: &str) {
    let json = std::fs::read_to_string(file).unwrap();
    let v: T = serde_json::from_str(&json).unwrap();
    let out = serde_json::to_string(&v).unwrap();
    let back: T = serde_json::from_str(&out).unwrap();
    println!("# {} serde parse ok, write {} B, round trip {}", doc, out.len(), if back == v { "same" } else { "DIFFERENT" });
    let (mn, md) = bench(|| { let t: T = serde_json::from_str(black_box(&json)).unwrap(); black_box(&t); });
    println!("{:<8} {:<5} parse {:9.1} us min {:9.1} us med {:7.0} MB/s", doc, "serde", mn, md, json.len() as f64 / md);
    let mut s = String::new();
    let (mn, md) = bench(|| {
        s.clear();
        // reuse the buffer, as the C++ harness does
        let mut buf = std::mem::take(&mut s).into_bytes();
        serde_json::to_writer(&mut buf, black_box(&v)).unwrap();
        s = unsafe { String::from_utf8_unchecked(buf) };
        black_box(&s);
    });
    println!("{:<8} {:<5} write {:9.1} us min {:9.1} us med {:7.0} MB/s ({} B)", doc, "serde", mn, md, s.len() as f64 / md, s.len());
}

#[derive(Deserialize)]
struct Coord { x: f64, y: f64, z: f64 }
#[derive(Deserialize)]
struct KDoc { coordinates: Vec<Coord> }

fn kostya(file: &str) {
    let json = std::fs::read_to_string(file).unwrap();
    let run = || {
        let d: KDoc = serde_json::from_str(black_box(&json)).unwrap();
        let n = d.coordinates.len() as f64;
        let (mut x, mut y, mut z) = (0.0, 0.0, 0.0);
        for c in &d.coordinates { x += c.x; y += c.y; z += c.z; }
        (x / n, y / n, z / n)
    };
    let r = run();
    println!("# kostya serde {:.12} {:.12} {:.12}", r.0, r.1, r.2);
    let mut t = Vec::new();
    for _ in 0..15 {
        let a = Instant::now();
        black_box(run());
        t.push(a.elapsed().as_secs_f64() * 1e3);
    }
    t.sort_by(|a, b| a.partial_cmp(b).unwrap());
    let md = t[t.len() / 2];
    println!("kostya {:<5} {:9.2} ms min {:9.2} ms med {:7.0} MB/s ok", "serde", t[0], md, json.len() as f64 / md / 1000.0);
}

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let want = |d: &str| a.len() < 2 || a[1] == d || a[1] == "all";
    let dir = std::env::var("NJ_DIR").unwrap_or(".".into());
    if want("twitter") { run_doc::<TwitterT>("twitter", &format!("{}/twitter.json", dir)); }
    if want("citm") { run_doc::<CitmT>("citm", &format!("{}/citm_catalog.json", dir)); }
    if want("canada") { run_doc::<CanadaT>("canada", &format!("{}/canada.json", dir)); }
    if a.len() > 1 && a[1] == "kostya" { kostya(&std::env::var("KJ_FILE").unwrap_or("kostya.json".into())); }
}
