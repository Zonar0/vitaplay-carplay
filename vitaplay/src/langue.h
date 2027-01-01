/*
 * Language of the screens: English by default (the Makefile defines ANGLAIS), French when built with
 * `make LANGUE=fr`.
 * Every text is written in both languages at the place where it is used.
 */
#pragma once

#ifdef ANGLAIS
#define TR(fr, en) en
#else
#define TR(fr, en) fr
#endif
