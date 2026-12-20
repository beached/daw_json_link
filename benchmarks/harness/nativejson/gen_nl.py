# Generate nlohmann from_json/to_json from daw_part.cpp contracts
import re, sys
src = open(sys.argv[1]).read()
out = ['#include <string_view>', '#include "types.h"', '#include <nlohmann/json.hpp>', 'using nlohmann::json;',
 'template<class T> static void nj_get( json const &j, char const *k, T &o ) { j.at( k ).get_to( o ); }',
 'template<class T> static void nj_get( json const &j, char const *k, std::optional<T> &o ) {',
 '\tauto it = j.find( k ); if( it == j.end( ) or it->is_null( ) ) o.reset( ); else o = it->template get<T>( ); }',
 'namespace nj {']
for m in re.finditer(r'json_data_contract<nj::(\w+)>\s*{(.*?)\n\t};', src, re.S):
    name, body = m.group(1), m.group(2)
    keys = re.findall(r'json_link<"(\w+)"', body)
    mems = re.findall(r'v\.(\w+)', body.split('to_json_data')[1])
    assert len(keys) == len(mems), name
    out.append(f'void from_json( json const &j, {name} &v ) {{')
    out += [f'\tnj_get( j, "{k}", v.{f} );' for k, f in zip(keys, mems)]
    out.append('}')
    out.append(f'void to_json( json &j, {name} const &v ) {{')
    # one assignment per member, as NLOHMANN_DEFINE_TYPE_* generates; json{ { "k", v }, ... } first builds a
    # two-element array (one more allocation) per member and then takes it apart
    out += [f'\tj["{k}"] = v.{f};' for k, f in zip(keys, mems)]
    out.append('}')
out.append('} // namespace nj')
out.append('''template<typename T>
static bool parse_impl( std::string_view s, T &out ) {
	json::parse( s ).get_to( out );
	return true;
}
template<typename T>
static bool write_impl( T const &v, std::string &out ) {
	out = json( v ).dump( );
	return true;
}''')
out.append('''bool nl_find( std::string_view s, std::uint64_t id, std::string &out ) {
	auto const j = json::parse( s );
	for( auto const &t : j.at( "statuses" ) ) {
		if( t.at( "id" ).get<std::uint64_t>( ) == id ) {
			out = t.at( "text" ).get<std::string>( );
			return true;
		}
	}
	return false;
}''')
out.append('''// amazon_cellphones: a DOM per line
bool nl_amazon( std::string_view s, nj::amazon_t &out ) {
	nj::for_each_line( s, [&]( std::string_view line ) {
		auto const j = json::parse( line );
		nj::amazon_add( out, j[1].get_ref<std::string const &>( ), j[5].get<double>( ), j[7].get<std::uint64_t>( ) );
	} );
	return true;
}''')
for t in ('twitter_t', 'citm_t', 'canada_t', 'cities_t', 'apache_t'):
    out.append(f'bool nl_parse( std::string_view s, nj::{t} &o ) {{ return parse_impl( s, o ); }}')
    out.append(f'bool nl_write( nj::{t} const &v, std::string &o ) {{ return write_impl( v, o ); }}')
print('\n'.join(out))
