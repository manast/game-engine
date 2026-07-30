/**
 * Minimal fixed-width integer and boolean types to keep the codebase ANSI C compliant.
 */
#ifndef RETRO_BASE_TYPES_H
#define RETRO_BASE_TYPES_H

#if defined(__WATCOMC__)
    /* Open Watcom already ships stdint, but we remain defensive. */
#endif

#if __STDC_VERSION__ >= 199901L
    #include <stdint.h>
    #include <stdbool.h>
#else
    typedef unsigned char uint8_t;
    typedef signed char int8_t;
    typedef unsigned short uint16_t;
    typedef signed short int16_t;
    typedef unsigned long uint32_t;
    typedef signed long int32_t;
    typedef unsigned long uintptr_t;
    typedef signed long intptr_t;
    /* Only define bool if not already defined (e.g., by stdbool.h) */
    #ifndef __bool_true_false_are_defined
        typedef unsigned char bool;
        #ifndef true
            #define true 1
        #endif
        #ifndef false
            #define false 0
        #endif
        #define __bool_true_false_are_defined 1
    #endif
#endif

#if defined(__WATCOMC__)
    #define RETRO_FAR __far
#else
    #define RETRO_FAR
#endif

#endif /* RETRO_BASE_TYPES_H */
