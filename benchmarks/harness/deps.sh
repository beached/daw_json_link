# Paths to the libraries under test; override in the environment
G=${GXX:-g++-16}                    # needs -freflection (gcc 16) for the simdjson part
CLANG=${CLANGXX:-clang++-21}
DAW_ROOT=${DAW_ROOT:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)}
HEADER_LIBRARIES=${HEADER_LIBRARIES:-$DAW_ROOT/../header_libraries}
GLAZE_DIR=${GLAZE_DIR:?set GLAZE_DIR to a glaze checkout}
SIMDJSON_DIR=${SIMDJSON_DIR:?set SIMDJSON_DIR to a simdjson checkout}
NLOHMANN_DIR=${NLOHMANN_DIR:?set NLOHMANN_DIR to a directory holding nlohmann/json.hpp}
DAW="-I$DAW_ROOT/include -I$HEADER_LIBRARIES/include"
GLZ="-I$GLAZE_DIR/include"
NL="-I$NLOHMANN_DIR"
SJ="$SIMDJSON_DIR/singleheader"
