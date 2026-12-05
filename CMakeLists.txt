cmake_minimum_required(VERSION 3.28)
project(orionpay_db_migrator)

set(CMAKE_CXX_STANDARD 20)

find_package(PostgreSQL REQUIRED)

# Incluir pacote nlohmann_json para leitura de JSON. Você precisará ter ela instalada,
# ou então configuraremos o FetchContent se você preferir não usar bibliotecas de sistema.
include(FetchContent)
FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.2/json.tar.xz)
FetchContent_MakeAvailable(json)

add_executable(orionpay_db_migrator main.cpp)

target_include_directories(orionpay_db_migrator PRIVATE ${PostgreSQL_INCLUDE_DIRS})
target_link_libraries(orionpay_db_migrator PRIVATE ${PostgreSQL_LIBRARIES} nlohmann_json::nlohmann_json)

# Copia o config.json do diretório fonte para a pasta de compilação (ex: cmake-build-debug)
# Isso garante que o executável encontre o arquivo, independentemente de onde a IDE o execute.
add_custom_command(TARGET orionpay_db_migrator POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/config.json"
    "$<TARGET_FILE_DIR:orionpay_db_migrator>/config.json"
)