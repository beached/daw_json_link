// serde_json twin of the C++ harness: same structs, same timing loop (20 warmup, >=50 samples and >=1.5 s, median)
mod types;
use serde::{de::DeserializeOwned, de::IgnoredAny, Deserialize, Serialize};
use std::collections::BTreeMap;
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

fn find(json: &str, id: u64) -> Option<String> {
    let d: FindDocT = serde_json::from_str(json).ok()?;
    d.statuses.into_iter().find(|t| t.id == id).map(|t| t.text)
}

fn find_tweet(file: &str) {
    let json = std::fs::read_to_string(file).unwrap();
    let r = find(&json, FIND_TWEET_ID);
    println!("# find_tweet serde {} {:?}", if r.is_some() { "found" } else { "NOT FOUND" }, r.unwrap_or_default());
    let (mn, md) = bench(|| { black_box(find(black_box(&json), FIND_TWEET_ID)); });
    println!("{:<8} {:<5} find  {:9.1} us min {:9.1} us med {:7.0} MB/s", "find_tweet", "serde", mn, md, json.len() as f64 / md);
}

// amazon_cellphones: serde_json's StreamDeserializer over the lines after the header; each line
// an array read as a tuple, IgnoredAny for the unused positions
type AmazonLine<'a> = (IgnoredAny, &'a str, IgnoredAny, IgnoredAny, IgnoredAny, f64, IgnoredAny, u64, IgnoredAny);

fn amazon(body: &str) -> BTreeMap<String, (f64, u64)> {
    let mut r: BTreeMap<String, (f64, u64)> = BTreeMap::new();
    for line in serde_json::Deserializer::from_str(body).into_iter::<AmazonLine>() {
        let (_, brand, _, _, _, rating, _, reviews, _) = line.unwrap();
        let v = rating * reviews as f64;
        match r.get_mut(brand) {
            Some(b) => { b.0 += v; b.1 += reviews; }
            None => { r.insert(brand.to_string(), (v, reviews)); }
        }
    }
    r
}

fn run_amazon(doc: &str, json: &str) {
    let body = &json[json.find('\n').unwrap() + 1..];
    let r = amazon(body);
    let total: f64 = r.values().map(|b| b.0).sum();
    let reviews: u64 = r.values().map(|b| b.1).sum();
    println!("# {} {} B, {} brands, {} reviews, rating sum {:.6}", doc, json.len(), r.len(), reviews, total);
    let (mn, md) = bench(|| { black_box(amazon(black_box(body))); });
    println!("{:<8} {:<5} parse {:9.1} us min {:9.1} us med {:7.0} MB/s", doc, "serde", mn, md, json.len() as f64 / md);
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
    if want("cities") { run_doc::<CitiesT>("cities", &format!("{}/cities.json", dir)); }
    if want("apache") { run_doc::<ApacheT>("apache", &format!("{}/apache_builds.json", dir)); }
    if want("find_tweet") { find_tweet(&format!("{}/find_tweet.json", dir)); }
    if want("amazon") || want("amazon_large") {
        let json = std::fs::read_to_string(format!("{}/amazon_cellphones.ndjson", dir)).unwrap();
        if want("amazon") { run_amazon("amazon", &json); }
        if want("amazon_large") {
            // as the C++ harness: the file, then its lines without the header until >= 10 MiB
            let lines = &json[json.find('\n').unwrap() + 1..];
            let mut big = json.clone();
            while big.len() < 10 * 1024 * 1024 { big.push_str(lines); }
            run_amazon("amazon_large", &big);
        }
    }
    if a.len() > 1 && a[1] == "kostya" { kostya(&std::env::var("KJ_FILE").unwrap_or("kostya.json".into())); }
}
