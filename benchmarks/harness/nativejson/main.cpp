#include "types.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cmath>
#include <sched.h>

NJ_DECL( daw )
NJ_DECL( daws )
NJ_DECL( glz )
NJ_DECL( nl )
#if defined( NJ_SJ )
NJ_DECL( sj )
#endif
NJ_AMAZON_DECL( daw )
NJ_AMAZON_DECL( daws )
NJ_AMAZON_DECL( dawt )
NJ_AMAZON_DECL( dawst )
NJ_AMAZON_DECL( glz )
NJ_AMAZON_DECL( nl )
#if defined( NJ_SJ )
NJ_AMAZON_DECL( sj )
NJ_AMAZON_DECL( sjt )
NJ_AMAZON_DECL( sjmt )
#endif
NJ_FIND_DECL( daw )
NJ_FIND_DECL( daws )
NJ_FIND_DECL( dawi )
NJ_FIND_DECL( dawsi )
NJ_FIND_DECL( glz )
NJ_FIND_DECL( nl )
#if defined( NJ_SJ )
NJ_FIND_DECL( sj )
#endif

static std::string load( char const *f ) {
	std::ifstream in( f, std::ios::binary );
	std::stringstream ss;
	ss << in.rdbuf( );
	auto s = ss.str( );
	s.reserve( s.size( ) + 128 ); // simdjson padding
	return s;
}

struct stat_t { double min, med; };
template<class F>
static stat_t bench( F &&f ) {
	using clk = std::chrono::steady_clock;
	if( char const *e = std::getenv( "NJ_ITERS" ) ) {
		// fixed count for perf: no warmup, no timing
		for( long i = std::atol( e ); i > 0; --i ) f( );
		return { 1, 1 };
	}
	for( int i = 0; i < 20; ++i ) f( );
	std::vector<double> t;
	auto const start = clk::now( );
	while( t.size( ) < 50 or clk::now( ) - start < std::chrono::milliseconds( 1500 ) ) {
		auto a = clk::now( );
		f( );
		auto b = clk::now( );
		t.push_back( std::chrono::duration<double, std::micro>( b - a ).count( ) );
	}
	std::sort( t.begin( ), t.end( ) );
	return { t.front( ), t[t.size( ) / 2] };
}

template<class T>
struct lib_t {
	char const *name;
	bool ( *parse )( std::string_view, T & );
	bool ( *write )( T const &, std::string & );
};

static bool g_only = false;
static char const *g_lib = nullptr, *g_op = nullptr;

template<class T>
static void run_doc( char const *doc, std::string const &json, std::vector<lib_t<T>> const &libs ) {
	// Validate: every parse result, written by daw, gives the same text
	std::string ref;
	{
		T t{ };
		if( not daw_parse( json, t ) ) { std::printf( "daw parse failed on %s\n", doc ); return; }
		daw_write( t, ref );
	}
	for( auto &l : libs ) {
		T t{ };
		if( not l.parse( json, t ) ) { std::printf( "%s: %s parse FAILED\n", doc, l.name ); continue; }
		std::string o;
		daw_write( t, o );
		std::string own;
		bool const wok = l.write( t, own );
		// and its own output reads back through daw to the same text
		T back{ };
		std::string o2;
		bool const rt = wok and daw_parse( own, back ) and ( daw_write( back, o2 ), o2 == ref );
		std::printf( "# %s %-5s parse %s, write %zu B, round trip %s\n", doc, l.name, o == ref ? "same" : "DIFFERENT",
		             own.size( ), rt ? "same" : "DIFFERENT" );
	}
	for( auto &l : libs ) {
		if( g_lib and std::strcmp( g_lib, l.name ) ) continue;
		if( not g_op or g_op[0] == 'p' ) {
			auto s = bench( [&] { T t{ }; (void)l.parse( json, t ); asm volatile( "" ::"r"( &t ) : "memory" ); } );
			std::printf( "%-8s %-5s parse %9.1f us min %9.1f us med %7.0f MB/s\n", doc, l.name, s.min, s.med, json.size( ) / s.med );
		}
		if( not g_op or g_op[0] == 'w' ) {
			T t{ };
			(void)l.parse( json, t );
			std::string out;
			(void)l.write( t, out );
			auto s = bench( [&] { (void)l.write( t, out ); asm volatile( "" ::"r"( out.data( ) ) : "memory" ); } );
			std::printf( "%-8s %-5s write %9.1f us min %9.1f us med %7.0f MB/s (%zu B)\n", doc, l.name, s.min, s.med, out.size( ) / s.med, out.size( ) );
		}
	}
}

struct find_lib_t {
	char const *name;
	bool ( *find )( std::string_view, std::uint64_t, std::string & );
};

static void run_find( std::string const &json ) {
	std::vector<find_lib_t> const libs{ { "daw", daw_find }, { "daws", daws_find }, { "dawi", dawi_find },
	                                    { "dawsi", dawsi_find }, { "glz", glz_find }, { "nl", nl_find }
#if defined( NJ_SJ )
	                                    , { "sj", sj_find }
#endif
	};
	// Validate: every library finds the same text
	std::string ref;
	if( not dawi_find( json, nj::find_tweet_id, ref ) ) { std::printf( "find_tweet: daw did not find the tweet\n" ); return; }
	for( auto &l : libs ) {
		std::string t;
		bool const ok = l.find( json, nj::find_tweet_id, t );
		std::printf( "# find_tweet %-5s %s \"%s\"\n", l.name, ok and t == ref ? "same" : "DIFFERENT", t.c_str( ) );
	}
	for( auto &l : libs ) {
		if( g_lib and std::strcmp( g_lib, l.name ) ) continue;
		auto s = bench( [&] { std::string t; (void)l.find( json, nj::find_tweet_id, t ); asm volatile( "" ::"r"( t.data( ) ) : "memory" ); } );
		std::printf( "%-8s %-5s find  %9.1f us min %9.1f us med %7.0f MB/s\n", "find_tweet", l.name, s.min, s.med, json.size( ) / s.med );
	}
}

unsigned nj::thread_count( ) {
	// the CPUs taskset allows, not every CPU in the machine
	cpu_set_t set;
	if( sched_getaffinity( 0, sizeof( set ), &set ) != 0 ) { return 1; }
	return static_cast<unsigned>( std::max( 1, CPU_COUNT( &set ) ) );
}

struct amazon_lib_t {
	char const *name;
	bool ( *run )( std::string_view, nj::amazon_t & );
	bool threaded;
};

// doc: name; json: the whole ndjson document, header line included (throughput is counted on it)
static void run_amazon( char const *doc, std::string const &json ) {
	std::vector<amazon_lib_t> const libs{ { "daw", daw_amazon, false },  { "daws", daws_amazon, false },
	                                      { "dawt", dawt_amazon, true }, { "dawst", dawst_amazon, true },
	                                      { "glz", glz_amazon, false },  { "nl", nl_amazon, false }
#if defined( NJ_SJ )
	                                      , { "sj", sj_amazon, false }, { "sjt", sjt_amazon, true },
	                                      { "sjmt", sjmt_amazon, true }
#endif
	};
	auto const body = std::string_view( json ).substr( json.find( '\n' ) + 1 );
	nj::amazon_t ref;
	daw_amazon( body, ref );
	double total = 0;
	std::uint64_t reviews = 0;
	for( auto const &[k, b] : ref ) { total += b.cumulative_rating; reviews += b.reviews_count; }
	std::printf( "# %s %zu B, %zu brands, %llu reviews, rating sum %.6f, %u threads\n", doc, json.size( ), ref.size( ),
	             static_cast<unsigned long long>( reviews ), total, nj::thread_count( ) );
	// Validate: the same brands and review counts; single-threaded rating sums exactly equal,
	// threaded ones (summed per part, then merged) within 1e-12
	for( auto &l : libs ) {
		nj::amazon_t r;
		bool ok = l.run( body, r ) and r.size( ) == ref.size( );
		for( auto const &[k, b] : ref ) {
			auto it = r.find( k );
			ok = ok and it != r.end( ) and it->second.reviews_count == b.reviews_count and
			     ( l.threaded ? std::fabs( it->second.cumulative_rating - b.cumulative_rating ) <= 1e-12 * std::fabs( b.cumulative_rating )
			                  : it->second.cumulative_rating == b.cumulative_rating );
		}
		std::printf( "# %s %-5s %s\n", doc, l.name, ok ? "same" : "DIFFERENT" );
	}
	for( auto &l : libs ) {
		if( g_lib and std::strcmp( g_lib, l.name ) ) continue;
		// pinned to one CPU there is nothing to thread; run those with taskset over several
		if( l.threaded and nj::thread_count( ) < 2 and not g_lib ) continue;
		auto s = bench( [&] { nj::amazon_t r; (void)l.run( body, r ); asm volatile( "" ::"r"( &r ) : "memory" ); } );
		std::printf( "%-8s %-5s parse %9.1f us min %9.1f us med %7.0f MB/s\n", doc, l.name, s.min, s.med, json.size( ) / s.med );
	}
}

// simdjson's large_amazon_cellphones: the file, then its lines without the header repeated
// until the document is at least 10 MiB
static std::string amazon_large( std::string const &json ) {
	auto const lines = json.substr( json.find( '\n' ) + 1 );
	std::string r = json;
	while( r.size( ) < 10 * 1024 * 1024 ) { r += lines; }
	r.reserve( r.size( ) + 128 ); // simdjson padding
	return r;
}

#define LIBS( T )                                                              \
	std::vector<lib_t<T>> {                                                    \
		{ "daw", daw_parse, daw_write }, { "daws", daws_parse, daws_write },     \
		  { "glz", glz_parse, glz_write }, { "nl", nl_parse, nl_write } SJ_LIB                                 \
	}
#if defined( NJ_SJ )
#define SJ_LIB , { "sj", sj_parse, sj_write }
#else
#define SJ_LIB
#endif

int main( int argc, char **argv ) {
	// main [doc] [lib] [p|w]
	char const *only_doc = argc > 1 ? argv[1] : nullptr;
	g_lib = argc > 2 ? argv[2] : nullptr;
	g_op = argc > 3 ? argv[3] : nullptr;
	auto want = [&]( char const *d ) { return not only_doc or not std::strcmp( only_doc, d ) or not std::strcmp( only_doc, "all" ); };
	if( want( "twitter" ) ) run_doc<nj::twitter_t>( "twitter", load( "twitter.json" ), LIBS( nj::twitter_t ) );
	if( want( "citm" ) ) run_doc<nj::citm_t>( "citm", load( "citm_catalog.json" ), LIBS( nj::citm_t ) );
	if( want( "canada" ) ) run_doc<nj::canada_t>( "canada", load( "canada.json" ), LIBS( nj::canada_t ) );
	if( want( "cities" ) ) run_doc<nj::cities_t>( "cities", load( "cities.json" ), LIBS( nj::cities_t ) );
	if( want( "apache" ) ) run_doc<nj::apache_t>( "apache", load( "apache_builds.json" ), LIBS( nj::apache_t ) );
	if( want( "find_tweet" ) ) run_find( load( "find_tweet.json" ) );
	if( want( "amazon" ) or want( "amazon_large" ) ) {
		auto const json = load( "amazon_cellphones.ndjson" );
		if( want( "amazon" ) ) run_amazon( "amazon", json );
		if( want( "amazon_large" ) ) run_amazon( "amazon_large", amazon_large( json ) );
	}
}
