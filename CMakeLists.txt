cmake_minimum_required(VERSION 3.16.3)
project(IMAP_Server C)

set(CMAKE_C_STANDARD 11)

add_executable(IMAP_Server src/main.c
        src/server/server.c
        src/server/server.h
        src/maildir/maildir.c
        src/maildir/maildir.h
        src/cli/cli.c
        src/cli/cli.h
        src/helper/helper.c
        src/helper/helper.h
        src/maildir/maildirdef.h
        src/server/session_pool.c
        src/server/session_pool.h)

set(FILE_PATH_MAILDIR "${CMAKE_SOURCE_DIR}/home")
add_definitions(-DFILE_PATH_MAILDIR="${FILE_PATH_MAILDIR}")

#find_package(OpenSSL REQUIRED)

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

#target_link_libraries(IMAP_Server pthread OpenSSL::Crypto)
target_link_libraries(IMAP_Server pthread)