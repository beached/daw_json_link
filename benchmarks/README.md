# Benchmarks

daw_json_link compared with [glaze](https://github.com/stephenberry/glaze),
[simdjson](https://github.com/simdjson/simdjson),
[nlohmann/json](https://github.com/nlohmann/json) and
[serde_json](https://github.com/serde-rs/json). Every library reads the same documents
into the same plain structs, and the harness checks that the results match.

* **nativejson**: the three documents from
  [nativejson-benchmark](https://github.com/miloyip/nativejson-benchmark)
  (twitter.json, citm_catalog.json, canada.json) are parsed into typed structs and
  serialized back. As in nativejson-benchmark, the combined score is the total bytes
  of all three documents divided by the total time.
* **kostya**: the [kostya/benchmarks](https://github.com/kostya/benchmarks) JSON test.
  It parses a 111 MB document of 524,288 `{x, y, z, name, opts}` objects and averages
  x, y and z.

Throughput is document bytes divided by the median time, in GB/s (10⁹ bytes/s).
Higher is better.

## nativejson: combined

![nativejson combined parse](images/nativejson_parse.png)

![nativejson combined serialize](images/nativejson_write.png)

## twitter.json

631 KB of tweets: mostly strings, with many optional members and nested objects.

![twitter](images/twitter.png)

## citm_catalog.json

1.7 MB of integers, string-to-string maps and arrays of small objects.

![citm_catalog](images/citm.png)

## canada.json

2.2 MB of GeoJSON: about 111k coordinate pairs, nearly all 15–17 significant digits.

![canada](images/canada.png)

## kostya

![kostya](images/kostya.png)

## What is measured

| Library | Parse | Serialize |
|---|---|---|
| daw_json_link `from_json` | `daw::json::from_json<T>` | `daw::json::to_json` (shared by both parsers) |
| daw_json_link `from_json_simd` | `daw::json::experimental::from_json_simd<T>` | |
| daw_json_link `json_array_range` (kostya only) | iterate `"coordinates"` without building a vector | |
| daw_json_link `json_simd_array_range` (kostya only) | SIMD version of the same | |
| glaze | `glz::read<{.error_on_unknown_keys = false}>` | `glz::write_json` |
| simdjson | on-demand, static reflection `doc.get<T>()`; kostya uses the hand-written on-demand loop | `simdjson::builder::to_json` |
| nlohmann/json | `json::parse(s).get_to(obj)` | `json(obj).dump()` |
| serde_json | `serde_json::from_str::<T>` (derive) | `serde_json::to_writer` into a reused buffer |

* The structs (`harness/nativejson/types.h`) use `std::string`, `std::optional`,
  `std::map`, `std::vector` and `std::array<double, 2>`. Each parse builds a fresh
  object, so allocation counts for every library.
* simdjson, nlohmann and serde write `null` for empty optionals. daw_json_link and glaze
  omit them, so twitter output is 463 KB for the first three and 422 KB for the last
  two. Serialize throughput uses each library's own output size.
* simdjson's reflection needs gcc 16 with `-freflection`, so it has gcc results only.
  serde is built with rustc (`-C target-cpu=native`, fat LTO).
* No timing includes file I/O. Each document is read into memory once, before
  timing starts, and every library parses that same buffer. The upstream kostya
  runner times the file read too; this harness doesn't.
* `nl_part.cpp` is generated from the daw contracts in `daw_part.cpp` by `gen_nl.py`.

## Setup

Intel i7-1185G7 (Tiger Lake, AVX-512), pinned to one core (`taskset -c 2`). Linux 7.0.
Built with `-O3 -march=native -DNDEBUG`, C++23 (simdjson part C++26).
nativejson numbers are the median of at least 50 runs and 1.5 s, after 20 warmup runs.
kostya numbers are the median of 15 runs (5 for nlohmann).

| | Version |
|---|---|
| daw_json_link | v3 7d2b54cd (header_libraries 2dc83508) |
| glaze | 5672ec8 |
| simdjson | 5.4.1 (f46c7b0) |
| nlohmann/json | 3.12.0 |
| serde_json | see `data/*/results_serde.txt` |
| gcc / clang | 16.2.0 / 21.1.8 |

## Layout and reproducing

```
benchmarks/
  README.md             this page
  plot.py               data/*/results_*.txt -> data/summary.csv + images/*.png (needs matplotlib)
  data/
    summary.csv         every measurement in one table
    nativejson/         raw harness output, one file per compiler
    kostya/
  images/
  harness/
    deps.sh             library paths (GLAZE_DIR, SIMDJSON_DIR, NLOHMANN_DIR, GXX, CLANGXX)
    nativejson/         C++ harness, one translation unit per library
    kostya/             C++ harness + gen.py (python port of kostya's generator, seed 42)
    serde/              Rust twin of both harnesses
```

```sh
cd benchmarks/harness/nativejson && ./build.sh gcc && ./build.sh clang
cd ../../../test_data && taskset -c 2 ../benchmarks/harness/nativejson/nj_gcc all > ../benchmarks/data/nativejson/results_gcc.txt

cd ../benchmarks/harness/kostya && ./build.sh gcc && python3 gen.py kostya.json
taskset -c 2 ./k_gcc > ../../data/kostya/results_gcc.txt

cd ../serde && RUSTFLAGS="-C target-cpu=native" cargo build --release
NJ_DIR=../../../test_data taskset -c 2 target/release/serde_bench all > ../../data/nativejson/results_serde.txt
KJ_FILE=../kostya/kostya.json taskset -c 2 target/release/serde_bench kostya > ../../data/kostya/results_serde.txt

cd ../.. && python3 plot.py
```
