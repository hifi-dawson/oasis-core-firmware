# D473: Sonix's png_scaled.c shrinks a PNG as it reads it, a row at a time, but only one of 8 bits a channel. One of 16
# went to stb_image, which opens it whole: 122 MB for 4000x4000, so it was refused. Its rows are read the same way here,
# twice as wide, and the upper 8 bits of each channel are what is shrunk, as stb_image takes them. Used by Makefile.sonix
# and asan-check.sh; the checkout is left as it is.
s/^	if (info\.bit_depth != 8 || info\.interlace != 0) {$/	if ((info.bit_depth != 8 \&\& (info.bit_depth != 16 || info.color_type == 3)) || info.interlace != 0) {/
s/^	int bpp = s->info\.channels; .*$/	int bpp = s->info.channels * (s->info.bit_depth \/ 8);/
s/^	s\.row_bytes = (size_t)info\.width \* info\.channels;$/	s.row_bytes = (size_t)info.width * info.channels * (info.bit_depth \/ 8);/
# The row is kept for the next one's filter before it is made half as wide, not after.
s/^	accumulate_row(s, data);$/	memcpy(s->prev_row, data, n);\
	for (size_t i = 0; s->info.bit_depth == 16 \&\& i < n \/ 2; i++)\
		data[i] = data[2 * i];\
	accumulate_row(s, data);/
/^	memcpy(s->prev_row, data, n);$/d
