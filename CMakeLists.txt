cmake_minimum_required(VERSION 3.16.3)

project(imap-server
    VERSION 0.1.0
    LANGUAGES C
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

add_executable(imap-server
    src/main.c
    src/server/server.c
    src/server/server.h
    src/maildir/maildir.c
    src/maildir/maildir.h
    src/maildir/maildirdef.h
    src/cli/cli.c
    src/cli/cli.h
    src/helper/helper.c
    src/helper/helper.h
    src/helper/maildir_helper.c
    src/helper/maildir_helper.h
)

target_include_directories(imap-server PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(imap-server PRIVATE
    FILE_PATH_MAILDIR="${CMAKE_CURRENT_SOURCE_DIR}/home"
)

target_compile_options(imap-server PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)

target_link_libraries(imap-server PRIVATE
    Threads::Threads
)
