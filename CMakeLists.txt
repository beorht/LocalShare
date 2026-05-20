cmake_minimum_required(VERSION 3.15)
project(LocalShare CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows cross-compile flags
if(WIN32 OR MINGW)
    set(PLATFORM_LIBS ws2_32 wsock32)
    # Статическая линковка runtime — .exe не требует libgcc/libstdc++ DLL
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static-libgcc -static-libstdc++ -static -lwinpthread -dynamic")
else()
    set(PLATFORM_LIBS pthread)
endif()

# Server
add_executable(server src/server/main.cpp)
target_include_directories(server PRIVATE src)
target_link_libraries(server PRIVATE ${PLATFORM_LIBS})

# Client
add_executable(client src/client/main.cpp)
target_include_directories(client PRIVATE src)
target_link_libraries(client PRIVATE ${PLATFORM_LIBS})
