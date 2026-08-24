/* Patched method table for old-Debian C.UTF-8. */
static struct collate_methods emulate_old_debian_c_utf8_collate_methods;
static struct ctype_methods emulate_old_debian_ctype_methods;


/* Drop-in replacement for .strncoll(). */
static int
emulate_old_debian_c_utf8_strncoll(const char *begin1, ssize_t maybe_size1,
				   const char *begin2, ssize_t maybe_size2,
				   pg_locale_t locale)
{
	const size_t size1 = maybe_size1 < 0 ? strlen(begin1) : maybe_size1;
	const size_t size2 = maybe_size2 < 0 ? strlen(begin2) : maybe_size2;
	const char *end1 = begin1 + size1;
	const char *end2 = begin2 + size2;

	/* Compare using our order lookup table. */
	while (begin1 < end1 && begin2 < end2)
	{
		int mblen1 = pg_mblen_range(begin1, end1);
		int mblen2 = pg_mblen_range(begin2, end2);
		int order1 = lookup(utf8_to_unicode((const unsigned char *) begin1));
		int order2 = lookup(utf8_to_unicode((const unsigned char *) begin2));

		if (order1 < order2)
			return -1;
		else if (order1 > order2)
			return 1;

		begin1 += mblen1;
		begin2 += mblen2;
	}

	/* Equal so far.  Tie-break using length. */
	if (begin2 < end2)
		return -1;
	else if (begin1 < end1)
		return 1;

	/* Equal. */
	return 0;
}

