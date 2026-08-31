#ifndef BASE_CTX_CRACK_H
#define BASE_CTX_CRACK_H

////////////////////////////////
//~ rjf: MSVC Extraction



////////////////////////////////
//~ rjf: Build Parameters

#if !defined(BUILD_DEBUG)
# define BUILD_DEBUG 1
#endif

#if !defined(BUILD_CONSOLE_OUTPUT)
# define BUILD_CONSOLE_OUTPUT 0
#endif

#define BUILD_LINK_MODE_SOURCE  0
#define BUILD_LINK_MODE_STATIC  1
#define BUILD_LINK_MODE_DYNAMIC 2

#if !defined(BUILD_ROOT_LINK_MODE)
# define BUILD_ROOT_LINK_MODE BUILD_LINK_MODE_SOURCE
#endif

#if !defined(BUILD_CORE)
# if BUILD_ROOT_LINK_MODE == BUILD_LINK_MODE_SOURCE
#  define BUILD_CORE 1
# elif BUILD_ROOT_LINK_MODE == BUILD_LINK_MODE_STATIC
#  define BUILD_CORE 1
# elif BUILD_ROOT_LINK_MODE == BUILD_LINK_MODE_DYNAMIC
#  define BUILD_CORE 0
# endif
#endif

#endif // BASE_CTX_CRACK_H
