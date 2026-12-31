#pragma once
#include <stdbool.h>
#include <stdint.h>
/* How a Chinese character is read in Mandarin, for names in pinyin order (D498). Its syllable in small letters, then its
 * tone as a capital, A to D and E for none, F to J the same for an u with two dots: a mark that no folded name holds and
 * that comes before any letter, so "xi" ends before "xian" goes on, and an u with dots comes after the plain one. Seven
 * bytes at most, with no zero after them. 0 for a character with no reading, and for anything not Chinese. */
#define PINYIN_READING_MAX 8
/* Which table the readings are from, kept beside a library's sort keys (library_set_readings): another when they change. */
#define PINYIN_TABLE 2
int pinyin_reading(uint32_t code, char *out);
/* Names that Oasis sorts itself (name_order.h) by it, or not. */
void pinyin_names(bool on);
