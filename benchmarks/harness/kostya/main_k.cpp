#include "k.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
KJ_DECL( daw ) KJ_DECL( dawi ) KJ_DECL( daws ) KJ_DECL( dawsi ) KJ_DECL( glz ) KJ_DECL( nl ) KJ_DECL( sj )
struct lib_t { char const *name; kj::result_t ( *run )( std::string_view ); };
int main( int argc, char **argv ) {
	std::ifstream in( "kostya.json", std::ios::binary );
	std::stringstream ss; ss << in.rdbuf( );
	std::string json = ss.str( );
	json.reserve( json.size( ) + 128 );
	lib_t libs[] = { { "daw", daw_run }, { "dawi", dawi_run }, { "daws", daws_run }, { "dawsi", dawsi_run },
	                 { "glz", glz_run }, { "nl", nl_run }, { "sj", sj_run } };
	kj::result_t const ref = daw_run( json );
	for( auto &l : libs ) {
		if( argc > 1 and std::strcmp( argv[1], l.name ) ) continue;
		auto r = l.run( json );
		bool const ok = std::fabs( r.x - ref.x ) < 1e-12 and std::fabs( r.y - ref.y ) < 1e-12 and std::fabs( r.z - ref.z ) < 1e-12;
		std::vector<double> t;
		int const iters = l.name[0] == 'n' ? 5 : 15;
		for( int i = 0; i < iters; ++i ) {
			auto a = std::chrono::steady_clock::now( );
			r = l.run( json );
			auto b = std::chrono::steady_clock::now( );
			asm volatile( "" ::"r"( &r ) : "memory" );
			t.push_back( std::chrono::duration<double, std::milli>( b - a ).count( ) );
		}
		std::sort( t.begin( ), t.end( ) );
		std::printf( "kostya %-5s %9.2f ms min %9.2f ms med %7.0f MB/s %s\n", l.name, t.front( ), t[t.size( ) / 2],
		             json.size( ) / t[t.size( ) / 2] / 1000.0, ok ? "ok" : "MISMATCH" );
	}
}
