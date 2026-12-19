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
* **cities** and **apache_builds**: two more documents run through the same harness,
  charted on their own and not part of the combined score.
* **find_tweet**: simdjson's find_tweet benchmark: fetch the text of one tweet by id.
* **amazon_cellphones**: simdjson's ndjson benchmark, single-threaded and multithreaded.
* **kostya**: the [kostya/benchmarks](https://github.com/kostya/benchmarks) JSON test.
  It parses a 111 MB document of 524,288 `{x, y, z, name, opts}` objects and averages
  x, y and z.

Throughput is document bytes divided by the median time, in GB/s (10⁹ bytes/s).
Higher is better. find_tweet and the per-line amazon chart show time instead.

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

## cities.json

13 MB: a top-level array of 128,769 `{country, name, lat, lng}` objects, all string
values; about one name in five has non-ASCII UTF-8. The coordinates are numbers inside strings
(`"lat": "42.46372"`), and every library keeps them as text.

![cities](images/cities.png)

## apache_builds.json

127 KB of Jenkins server state: arrays of small `{name, url, color}` objects, with
whitespace-heavy formatting. The three empty objects (`assignedLabels`, `overallLoad`,
`unlabeledLoad`) are not mapped, so every library skips them.

![apache_builds](images/apache.png)

## find_tweet

simdjson's `find_tweet` benchmark: return the `text` of the status whose `id` is
505874901689851904, the 14th of 100 in `"statuses"`. `find_tweet.json` is twitter.json
with exact integer ids (twitter.json's ids were rounded through a double). The chart
shows the median time per find, on a log scale, not GB/s: the daw ranges never read past
the 14th status (about 80 KB of the 631 KB), so bytes over time would not be a scan rate.
simdjson also stops there, but indexes the whole document first.

There are two ways to do it, and the chart shows both:

* **Stop at the match**: daw_json_link `json_array_range` / `json_simd_array_range`
  over `"statuses"`, mapping only `id` and `text` (text as a `std::string_view`, as in
  [find_tweet_test.cpp](../tests/src/find_tweet_test.cpp)), and simdjson's own
  on-demand loop.
* **Parse, then search**: daw_json_link `from_json` / `from_json_simd`, glaze and serde
  read `{statuses: [{id, text}]}` into a vector and search it; nlohmann parses the whole
  DOM and loops over it.

![find_tweet](images/find_tweet.png)

## amazon_cellphones

simdjson's `amazon_cellphones` benchmark on newline-delimited JSON: each line after the
header is an array; per brand (position 1), sum rating (5) × reviews (7) and reviews.
It runs on `amazon_cellphones.ndjson` (277 KB, 792 lines) and on simdjson's
`large_amazon_cellphones` input, built in memory the same way: the file, then its lines
without the header repeated until the document is at least 10 MiB (10,548,466 bytes).

| Row | How |
|---|---|
| daw_json_link json_lines_range | `json_lines_range` of a positional tuple mapping (positions 1, 5, 7), as in [amazon_cellphones_test.cpp](../tests/src/amazon_cellphones_test.cpp) |
| daw_json_link from_json_simd per line | the same mapping, `from_json_simd` on each line |
| daw_json_link …, 8 threads | `json_lines_blocks` cuts the document into 64 KiB blocks at line ends; threads claim blocks from a shared counter, each with its own map, merged after the join (see the [JSON Lines cookbook](../docs/cookbook/json_lines.md#parsing-on-several-threads)). The `from_json_simd` row parses each line of a block with `from_json_simd` |
| simdjson iterate_many | simdjson's own loop, with error codes |
| simdjson iterate_many, threaded | the same with `parser.threaded = true`: the next batch is indexed on a second thread |
| simdjson slice_at, 8 threads | [iterate_many.md, "Parsing on many threads"](https://github.com/simdjson/simdjson/blob/master/doc/iterate_many.md#parsing-on-many-threads): `slice_at` 64 KiB blocks claimed from a shared counter, a parser and a map per thread |
| glaze, nlohmann | each line read on its own: a tuple with `glz::skip` for the unused positions; a DOM |
| serde_json | `StreamDeserializer` of `(IgnoredAny, &str, …, f64, IgnoredAny, u64, IgnoredAny)` |

Single-threaded rows are pinned to one core like everything else. The threaded rows run on
all 8 hardware threads of the 4-core machine (`taskset -c 0-7`), start their threads on every
call, and are checked to give the same per-brand sums within 1e-12 (summing per part changes
the rounding); every other row matches daw's sums exactly. On the 277 KB file, starting the
threads costs more than the parse saves, so every threaded row is slower than a single thread.

The test machine is a 4-core laptop, and its clock speed swings by about 1.7x under an
8-thread load, so the threaded rows' absolute times depend on its state when they ran. They
are run alternately, three rounds each, and the chart shows each row's middle round; the
ratio between rows within a round is the stable part.

![amazon_cellphones](images/amazon.png)

### Per line: where the time goes

`harness/amazon_lines` takes the single-threaded per-line rows apart on the 10 MiB input,
with daw_json_link and simdjson built into one binary by the same compiler. "Line ends
given" rows get the line views found before timing, so they measure parsing alone; "finding
line ends" is the `from_json_simd` row above, which searches for each line feed
(`std::string_view::find`) before parsing the line. Each row is the middle of 5 rounds in
which all rows run in turn.

![amazon_cellphones per line](images/amazon_lines.png)

Given the same line views, `from_json_simd` is within 4% of simdjson's `iterate()` with gcc
and 21% behind with clang. Most of the remaining gap to `iterate_many` is the separate
search for line ends: simdjson takes document boundaries from the structural index it
builds anyway. With perf (gcc), per line: daw_json_link 1295 instructions and 429 cycles,
simdjson 1171 and 385; stage 1 (the structural index) is 233 against 199 cycles of those,
building and walking the rest within about 5%.

## kostya

![kostya](images/kostya.png)

## What is measured

| Library | Parse | Serialize |
|---|---|---|
| daw_json_link `from_json` | `daw::json::from_json<T>` | `daw::json::to_json` (shared by both parsers) |
| daw_json_link `from_json_simd` | `daw::json::experimental::from_json_simd<T>` | |
| daw_json_link `json_array_range` (kostya, find_tweet) | iterate `"coordinates"` / `"statuses"` without building a vector | |
| daw_json_link `json_simd_array_range` (kostya, find_tweet) | SIMD version of the same | |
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
* simdjson's reflection needs gcc 16 with `-freflection`, so it has gcc results only,
  except on kostya: its hand-written on-demand loop needs no reflection, so it is built
  with both compilers.
  serde is built with rustc (`-C target-cpu=native`, fat LTO), with serde_json's
  `float_roundtrip` feature: without it serde_json does not round floats correctly
  (canada parses to different doubles), and every C++ library here does. With it,
  serde's canada parse takes 5.0 ms instead of 2.9 ms.
* serde runs in its own process, so it is not compared against daw's results like the
  C++ libraries. Instead each of its parses must survive a write and read back unchanged,
  its canada output is byte-for-byte the size of simdjson's, its find_tweet text matches,
  and its kostya averages agree with a Python reference to 12 digits.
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
| simdjson | 5.4.1 (e1aec42) |
| nlohmann/json | 3.12.0 |
| serde_json | 1.0.157 (serde 1.0.230), versions pinned in `harness/serde/Cargo.lock` |
| gcc / clang / rustc | 16.2.0 / 21.1.8 / 1.100.1 |

## Layout and reproducing

```
benchmarks/
  README.md             this page
  plot.py               data/*/results_*.txt -> data/summary.csv + images/*.png (needs matplotlib)
  data/
    summary.csv         every measurement in one table
    nativejson/         raw harness output, one file per compiler
    kostya/
    amazon_lines/
  images/
  harness/
    deps.sh             library paths (GLAZE_DIR, SIMDJSON_DIR, NLOHMANN_DIR, GXX, CLANGXX)
    nativejson/         C++ harness, one translation unit per library
    amazon_lines/       per-line breakdown of amazon_cellphones, daw_json_link and simdjson
    kostya/             C++ harness + gen.py (python port of kostya's generator, seed 42)
    serde/              Rust twin of both harnesses
```

```sh
cd benchmarks/harness/nativejson && ./build.sh gcc && ./build.sh clang
cd ../../../test_data && taskset -c 2 ../benchmarks/harness/nativejson/nj_gcc all > ../benchmarks/data/nativejson/results_gcc.txt
# threaded amazon rows: on every CPU, alternating, middle of 3 rounds
../benchmarks/harness/nativejson/run_threaded.sh ../benchmarks/harness/nativejson/nj_gcc >> ../benchmarks/data/nativejson/results_gcc.txt

cd ../benchmarks/harness/kostya && ./build.sh gcc && python3 gen.py kostya.json
taskset -c 2 ./k_gcc > ../../data/kostya/results_gcc.txt

cd ../amazon_lines && ./build.sh gcc && ./build.sh clang
cd ../../../test_data && taskset -c 2 ../benchmarks/harness/amazon_lines/al_gcc > ../benchmarks/data/amazon_lines/results_gcc.txt
cd ../benchmarks/harness/serde && RUSTFLAGS="-C target-cpu=native" cargo build --release
NJ_DIR=../../../test_data taskset -c 2 target/release/serde_bench all > ../../data/nativejson/results_serde.txt
KJ_FILE=../kostya/kostya.json taskset -c 2 target/release/serde_bench kostya > ../../data/kostya/results_serde.txt

cd ../.. && python3 plot.py
```
