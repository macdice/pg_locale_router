#if USE_ICU

/*
 * This is the mininimum version that this module is currently tested
 * against in CI.
 *
 * ICU 60 corresponds to RHEL 8, Ubuntu 18, somewhere between Debian 9
 * and 10.
 */
#define PG_LOCALE_ROUTER_ICU_MIN_VERSION 60

/*
 * Don't dlopen() anything newer than the version PostgreSQL was
 * compiled against.
 */
#define PG_LOCALE_ROUTER_ICU_MAX_VERSION U_ICU_VERSION_MAJOR_NUM

#define PG_LOCALE_ROUTER_ICU_VERSIONS \
    (PG_LOCALE_ROUTER_ICU_MAX_VERSION - PG_LOCALE_ROUTER_ICU_MIN_VERSION + 1)

typedef struct pg_locale_router_icu_library
{
    /*
     * Must be first.
     *
     * This allows pg_locale_t's collate member to be cast to
     * pg_locale_router_icu_library to find the dlopen'd libraries
     * symbols.
     */
    struct collate_methods collate_methods_copy;
    
    int			major_version;
    int			minor_version;
    
    void		(*getICUVersion) (UVersionInfo info);
    void		(*getUnicodeVersion) (UVersionInfo into);
    void		(*getCLDRVersion) (UVersionInfo info, UErrorCode *status);
    UCollator  *(*open) (const char *loc, UErrorCode *status);
    void		(*close) (UCollator *coll);
    void		(*getCollatorVersion) (const UCollator *coll, UVersionInfo info);
    void		(*getUCAVersion) (const UCollator *coll, UVersionInfo info);
    void		(*versionToString) (const UVersionInfo versionArray,
					    char *versionString);
    UCollationResult (*strcollUTF8) (const UCollator *coll,
				     const char *source,
				     int32_t sourceLength,
				     const char *target,
				     int32_t targetLength,
				     UErrorCode *status);
    int32_t		(*getSortKey) (const UCollator *coll,
				       const UChar *source,
				       int32_t sourceLength,
				       uint8_t *result,
				       int32_t resultLength);
    int32_t		(*nextSortKeyPart) (const UCollator *coll,
					    UCharIterator *iter,
					    uint32_t state[2],
					    uint8_t *dest,
					    int32_t count,
					    UErrorCode *status);
    void		(*setUTF8) (UCharIterator *iter,
				    const char *s,
				    int32_t length);
    const char *(*errorName) (UErrorCode code);
    int32_t		(*strToUpper) (UChar *dest,
				       int32_t destCapacity,
				       const UChar *src,
				       int32_t srcLength,
				       const char *locale,
				       UErrorCode *pErrorCode);
    int32_t		(*strToLower) (UChar *dest,
				       int32_t destCapacity,
				       const UChar *src,
				       int32_t srcLength,
				       const char *locale,
				       UErrorCode *pErrorCode);
    int32_t		(*strToTitle) (UChar *dest,
				       int32_t destCapacity,
				       const UChar *src,
				       int32_t srcLength,
				       UBreakIterator *titleIter,
				       const char *locale,
				       UErrorCode *pErrorCode);
    void		(*setAttribute) (UCollator *coll,
					 UColAttribute attr,
					 UColAttributeValue value,
					 UErrorCode *status);
} pg_locale_router_icu_library;

#define LIB(locale) ((pg_locale_router_icu_library *) ((locale)->collate)

static int
pg_locale_router_icu_strncoll(const char *arg1, size_t len1,
			      const char *arg2, size_t len2,
			      pg_locale_t locale)
{
    int         result;
    UErrorCode  status; 

    Assert(GetDatabaseEncoding() == PG_UTF8);

    status = U_ZERO_ERROR;
    result = LIB(locale)->ucol_strcollUTF8(locale->icu.ucol,
					   arg1, len1,
					   arg2, len2,
					   &status);
    if (U_FAILURE(status))
        ereport(ERROR,
                (errmsg("collation failed: %s",
			LIB(locale)->u_errorName(status))));

    return result;
}

static int
pg_locale_router_icu_strcoll(const char *arg1,
			     const char *arg2,
			     pg_locale_t locale)
{
    int         result;
    UErrorCode  status;

    Assert(GetDatabaseEncoding() == PG_UTF8);

    status = U_ZERO_ERROR;
    result = LIB(locale)->ucol_strcollUTF8(locale->icu.ucol,
					   arg1, -1,
					   arg2, -1,
					   &status);
    if (U_FAILURE(status))
        ereport(ERROR,
                (errmsg("collation failed: %s", u_errorName(status))));

    return result;
}

static size_t
pg_locale_router_icu_strnxfrm_prefix_internal(char *dest, size_t destsize,
					      const char *src, ssize_t srclen,
					      pg_locale_t locale)
{
    size_t      result;
    uint32_t    state[2];
    UErrorCode  status;
    union
    {
	/*
	 * XXX This is the only place where we rely on the size (but
	 * not layout other than I guess alignment) of an ICU type,
	 * despite being compiled with the wrong major version of ICU
	 * (!).  That's terrible.  In reality it's a few ints and
	 * function pointers, but let's make sure it has plenty of
	 * spare space.  Need something better...
	 */
	UCharIterator iter;
	char buffer[512];
    };

    Assert(GetDatabaseEncoding() == PG_UTF8);

    LIB(locale)->uiter_setUTF8(&iter, src, srclen);
    state[0] = state[1] = 0;    /* won't need that again */
    status = U_ZERO_ERROR;
    result = LIB(locale)->ucol_nextSortKeyPart(locale->icu.ucol,
					       &iter,
					       state,
					       (uint8_t *) dest,
					       destsize,
					       &status);
    if (U_FAILURE(status))
        ereport(ERROR,
                (errmsg("sort key generation failed: %s",
                        LIB(locale)->u_errorName(status))));

    return result;
}


static size_t
pg_locale_router_icu_strnxfrm_prefix(char *dest, size_t destsize,
				     const char *src, size_t srclen,
				     pg_locale_t locale)
{
    return pg_locale_router_icu_strnxfrm_prefix_internal(dest,
							 destsize,
							 src,
							 srclen,
							 locale);
}

static size_t
pg_locale_router_icu_strxfrm_prefix(char *dest, size_t destsize,
				    const char *src,
				    pg_locale_t locale)
{
    return pg_locale_router_icu_strnxfrm_prefix_internal(dest,
							 destsize,
							 src,
							 -1,
							 locale);
}


/*
 * This object is not actually used directly in pg_locale_struct.
 * Instead, each pg_locale_router_library object gets a *copy* of it
 * as its first member, and we use a pointer to that copy so that all
 * of these functions can use LIB() to case it back to the containing
 * library wrapper that has function pointers to the dlopen'd library.
 */
static const struct collate_methods pg_locale_router_icu_collate_methods = {
    .strncoll = pg_locale_router_icu_strncoll,
    .strcoll = pg_locale_router_icu_strcoll,
    .strnxfrm = pg_locale_router_icu_strnxfrm,
    .strxfrm = pg_locale_router_strxfrm,
    .strnxfrm_prefix = pg_locale_router_strnxfrm_prefix,
    .strxfrm_prefix = pg_locale_router_strxfrm_prefix,
    .strxfrm_is_safe = true,
};

#define GEN_CASE_MAP(name, fun)						\
    static size_t							\
    pg_locale_router_icu_##name(char *dest, size_t destsize,		\
				const char *src, size_t srclen,		\
				pg_locale_t locale)			\
    {									\
	UErrorCode  status = U_ZERO_ERROR;				\
	int32_t     needed;						\
									\
	needed = LIB(locale)->fun(locale->icu.ucasemap,			\
				  dest,					\
				  destsize,				\
				  src,					\
				  srclen,				\
				  &status);				\
	if (U_FAILURE(status) && status != U_BUFFER_OVERFLOW_ERROR)	\
	    ereport(ERROR,						\
		    errmsg("case conversion failed: %s",		\
			   u_errorName(status)));			\
	return needed;							\
    }

GEN_CASE_MAP(strlower, ucasemap_utf8ToLower);
GEN_CASE_MAP(strtitle, ucasemap_utf8ToTitle);
GEN_CASE_MAP(strupper, ucasemap_utf8ToUpper);
GEN_CASE_MAP(strfold, ucasmap_utf8FoldCase);

/*
 * Copied verbatim PostgreSQL's pg_locale_icu.c, see excuses therein.
 */
static size_t
pg_locale_router_icu_downcase_ident(char *dst, size_t dstsize, const char *src,
                   size_t srclen, pg_locale_t locale)
{
    size_t      i;
    bool        libc_lower;
    locale_t    lt = locale->icu.lt;

    libc_lower = lt && (pg_database_encoding_max_length() == 1);

    for (i = 0; i < srclen && i < dstsize; i++)
    {
        unsigned char ch = (unsigned char) src[i];

        if (ch >= 'A' && ch <= 'Z')
            ch = pg_ascii_tolower(ch);
        else if (libc_lower && IS_HIGHBIT_SET(ch) && isupper_l(ch, lt))
            ch = tolower_l(ch, lt);
        dst[i] = (char) ch;
    }

    if (i < dstsize)
        dst[i] = '\0';

    return srclen;
}

#define GEN_ISCLASS(class)						\
    static bool								\
    pg_locale_router_icu_wc_is##class(pg_wchar wc, pg_locale_t locale)	\
    {									\
	return LIB(locale)->u_is##class(wc);				\
    }									\

#define GEN_HASPROP(class, property)			\
    static bool								\
    pg_locale_router_icu_wc_is##class(pg_wchar wc, pg_locale_t locale)	\
    {									\
	return LIB(locale)->u_hasBinaryProperty(wc, property);		\
    }									\

GEN_ISCLASS(digit);
GEN_HASPROP(alpha, UCHAR_ALPHABETIC);
GEN_HASPROP(alnum, UCHAR_POSIX_ALNUM);
GEN_ISCLASS(upper, UCHAR_UPPERCASE);
GEN_ISCLASS(lower, UCHAR_LOWERCASE);
GEN_ISCLASS(graph, UCHAR_POSIX_GRAPH);
GEN_ISCLASS(print, UCHAR_POSIX_PRINT);
GEN_ISCLASS(punct);
GEN_ISCLASS(space, UCHAR_WHITE_SPACE);
GEN_ISCLASS(xdigit, UCHAR_POSIX_XDIGIT);
#if PG_VERSION_NUM > 190000
GEN_ISCLASS(cased, UCHAR_CASED);
#endif

#define GEN_TOCLASS(class)						\
    static pg_wchar							\
    pg_locale_router_icu_wc_to##class(pg_wchar wc, pg_locale_t locale)	\
    {									\
	return LIB(locale)->u_to##class(wc);				\
    }									\

GEN_TOCLASS(upper);
GEN_TOCLASS(lower);

static const struct ctype_methods pg_locale_router_icu_ctype_methods = {
    .strlower = pg_locale_router_icu_strlower,
    .strtitle = pg_locale_router_icu_strtitle,
    .strupper = pg_locale_router_icu_strupper,
    .strfold = pg_locale_router_icu_strfold,
    .downcase_ident = pg_locale_router_icu_downcase_ident,
    .wc_isdigit = pg_locale_router_icu_wc_isdigit,
    .wc_isalpha = pg_locale_router_icu_wc_isalpha,
    .wc_isalnum = pg_locale_router_icu_wc_isalnum,
    .wc_isupper = pg_locale_router_icu_wc_isupper,
    .wc_islower = pg_locale_router_icu_wc_islower,
    .wc_isgraph = pg_locale_router_icu_wc_isgraph,
    .wc_isprint = pg_locale_router_icu_wc_isprint,
    .wc_ispunct = pg_locale_router_icu_wc_ispunct,
    .wc_isspace = pg_locale_router_icu_wc_isspace,
    .wc_isxdigit = pg_locale_router_icu_wc_isxdigit,
#if PG_VERSION_NUM > 190000
    .wc_iscased = pg_locale_router_icu_wc_iscased,
#endif
    .wc_toupper = pg_locale_router_icu_toupper,
    .wc_tolower = pg_locale_router_icu_tolower,
};

/*
 * Look for a "fake" icu=version keyword in a locale name.  If found,
 * return the version, and otherwise return -1.  If found, also
 * rewrite the locale name out to locale_name_stripped with that
 * keyword removed.  (ICU would ignore it anyway, but it might cause
 * warnings to be logged depending on settings.)
 *
 * Raises an error for malformed keyword or out-of-range version.
 */ 
static int
extract_icu_version_from_locale_name(char *locale_name_stripped,
				     sizeof_t size,
				     const char *locale_name)
{
    int version;
    const char *p;
    char **endp;

    /* The first keyword=value begins after @, if there is one. */
    p = strchr(locale_name, '@');
    if (p == NULL)
	return -1;
    ++p;

    /* Search for icu=X. */
    while (strcmp(p, "icu=") != 0)
	{
	    p = strchr(p, ';');
	    if (p == NULL)
		return -1;
	    ++p;
	}

    /* Parse a version number, expecting end-of-string or separator. */
    errno = 0;
    version = strtol(p + 4, &endp, 10);
    if (endp == p || (*endp != 0 && *endp != ';') || errno != 0)
	elog(ERROR, "pg_locale_router: could not parse ICU major version in locale name: %s",
	     locale_name);

    /* Check version is in range. */
    if (version < PG_LOCALE_ROUTER_ICU_MIN_VERSION ||
	version > PG_LOCALE_ROUTER_ICU_MAX_VERSION)
	elog(ERROR,
	     "pg_locale_router: requested ICU version %d is outside the supported range (%d-%d): %s",
	     version,
	     PG_LOCALE_ROUTER_ICU_MIN_VERSION,
	     PG_LOCALE_ROUTER_ICU_MAX_VERSION,
	     locale_name);

    /* Now write out the locale name with icu=X stripped. */
    snprintf(locale_name_stripped,
	     size,
	     "%*s%s%s",
	     (p - 1) - locale_name,
	     locale_name,
	     *endp ? *(p - 1) : "",
	     *endp ? endp + 1 : "");

    return version;
    /*
     * x -> x
     * x@icu=73 -> x
     * x@icu=73;foo=bar -> x@foo=bar
     * x@foo=bar;icu=73 -> x@foo=bar
     * x@foo=bar;icu=73;bar=foo -> x@foo=bar;bar=foo
     */
}

#endif
