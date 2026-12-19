# JSON Lines Support

[JSON Lines](https://jsonlines.org/) is in the form of an iterator `daw::json::json_lines_iterator` and a range `daw::json::json_lines_range` like object. They allow iteration over each lines in the JSON Lines file.

## Parsing JSON Lines

A working example can be seen at [json_lines_test.cpp](../../tests/src/json_lines_test.cpp)

```json lines
{
  "a": 1,
  "b": false
}
{
  "a": 2,
  "b": true
}
```

The code to iterate over these elements can look like

```cpp
struct Element {
  int a;
  bool b;
};

namespace daw::json {
  template<>
  struct json_data_contract<Element> {
    static constexpr char const a[] = "a";
    static constexpr char const b[] = "b";
    using type = json_member_list<json_link<a, int>, json_link<b, bool>>;
  };
} // namespace daw::json

int main( ) {
  auto jl_range = daw::json::json_lines_range<Element>( json_lines_doc );
  for( Element e : jl_range ) {
    std::cout << e.a << ", " << e.b << '\n';
  }  
}
```

## Parsing on several threads

Lines are independent, so a JSON Lines document can be parsed on several threads. `daw::json::json_lines_blocks` divides the document into blocks of about `block_size` bytes (64 KiB by default), each moved forward to just after a line feed, so no line is split: block `i` holds the lines that start in `[i * block_size, (i + 1) * block_size)`. `blocks[i]` is a `json_lines_range` over those lines, and `blocks.block_document( i )` is their text as a `std::string_view`. The library starts no threads; the caller does. A working example is in [json_lines_blocks_test.cpp](../../tests/src/json_lines_blocks_test.cpp).

```cpp
auto const blocks = daw::json::json_lines_blocks<Element>( json_lines_doc );
auto next = std::atomic<std::size_t>{ 0 };
auto const num_threads = std::thread::hardware_concurrency( );
auto sums = std::vector<int>( num_threads );
auto threads = std::vector<std::thread>( );
for( unsigned t = 0; t < num_threads; ++t ) {
  threads.emplace_back( [&, t] {
    // Claim blocks from a shared counter until there are none left
    for( std::size_t i; ( i = next.fetch_add( 1 ) ) < blocks.size( ); ) {
      for( Element e : blocks[i] ) {
        sums[t] += e.a;
      }
    }
  } );
}
for( auto & th : threads ) {
  th.join( );
}
```

* Claim blocks from a shared counter rather than giving each thread a fixed share. Threads start one after another, and with fixed shares the call lasts until the last thread to start finishes its whole share; with the counter, threads that start early take more blocks.
* Keep per-thread results (like `sums` above) and combine them after the join, so the threads do not contend.
* Pick a block size larger than most lines. A line longer than the block is not split: it stays in the block where it starts and leaves the blocks it covers empty. Smaller blocks balance the work better.
* Each document must be on one line: a line feed may only occur between documents. A document pretty-printed over several lines would be cut.
* `json_lines_blocks` replaces `partition_jsonl_document`, which cut the document into one fixed part per thread.

## Serializing to JSON Lines

Staring with the `Element` type in the previous example, one can output to a JSON Line document as follows.

```cpp
std::vector<Element> elements = get_element_vector( );
auto result = std::string( );
for( auto const & e : elements ) {
  daw::json::to_json( e, result );
  result += '\n';
}
```