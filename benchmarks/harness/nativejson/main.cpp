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

NJ_DECL( daw )
NJ_DECL( daws )
NJ_DECL( glz )
NJ_DECL( nl )
#if defined( NJ_SJ )
NJ_DECL( sj )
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
}
