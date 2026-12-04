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
    src/helper/arena.c
    src/helper/arena.h
    src/helper/da.c
    src/helper/da.h
    src/helper/maildir_helper.c
    src/helper/maildir_helper.h
    src/helper/range_set.c
    src/helper/range_set.h
    src/helper/hash_table.c
    src/helper/hash_table.h
    src/imap/imap.h
    src/imap/imap.c
    src/email/email.c
    src/email/email.h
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
    -Wno-unused-function
)

target_link_libraries(imap-server PRIVATE
    Threads::Threads
)

find_program(CLANG_FORMAT_EXE clang-format)

if(CLANG_FORMAT_EXE)
    file(GLOB_RECURSE C_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
    )

    add_custom_target(format
        COMMAND "${CLANG_FORMAT_EXE}" -i ${C_SOURCES}
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Formatting C source files with clang-format"
        VERBATIM
    )
endif()
