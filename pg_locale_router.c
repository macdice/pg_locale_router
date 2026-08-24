#include "postgres.h"

#include "fmgr.h"
#include "utils/pg_locale.h"

#include <langinfo.h>
#include <limits.h>

#if PG_VERSION_NUM < 150000
#error "PostgreSQL 15+ required"
#endif

/* GUCs. */

static char *pg_locale_router_databases;

static char *pg_locale_router_libc_names;
static char *pg_locale_router_libc_prefix;
static char *pg_locale_router_libc_modifier;
static bool pg_locale_router_libc_emulate_old_debian_c_utf8;
static char *pg_locale_router_libc_locale_path;
static char *pg_locale_router_libc_version;

static char *pg_locale_router_icu_names;
static char *pg_locale_router_icu_libicui18n_path;
static char *pg_locale_router_icu_libicuuc_path;




static pg_locale_t pg_locale_router_create_pg_locale(char collprovider,
						     Oid collid,
						     MemoryContext context);
static char *pg_locale_router_actual_version(char collprovider,
					     const char *locale_name);


PG_MODULE_MAGIC_EXT(
                    .name = "pg_locale_router",
                    .version = PG_VERSION
);

static bool
is_libc_locale(pg_locale_t locale)
{
	/*
	 * Use available clues to detect the libc provider (builtin wouldn't set
	 * collate, and ICU would set strxfrm_is_safe).
	 */
	return locale->collate && !locale->collate->strxfrm_is_safe;
}

static bool
is_icu_locale(pg_locale_t locale)
{
	return locale->collate && locale->collate->strxfrm_is_safe;
}

static void
reroute_locale(pg_locale_t locale)
{
	if (is_libc_locale)
	{
	}
}

void
_PG_init(void)
{
//		static struct collate_methods patched_collate_methods;
//		pg_locale_t locale = pg_database_locale();
	if (!process_shared_preload_libraries_in_progress)
		elog(ERROR,
			 "pg_locale_router: should be in shared_preload_libraries");

	if (pg_create_locale_hook)
		elog(ERROR,
			 "pg_locale_router: pg_create_locale_hook already set");
	if (get_collation_actual_version_hook)
		elog(ERROR,
			 "pg_locale_router: get_collation_version_hook already set");

	/*
	 * Install hooks.
	 *
	 * XXX Requires a small PostgreSQL patch to add these hooks...
	 */
	pg_create_locale_hook = pg_router_create_locale;
	get_collation_actual_version_hook = pg_router_get_collation_actual_version;

	/* Define GUCs. */
	DefineCustomStringVariable("pg_locale_router.databases",
				   "Comma-separated list of database names in which to redirect collation/ctype operations, or * for all.",
				   NULL,
				   &pg_locale_router_databases,
				   "*",
				   PGC_POSTMASTER,
				   0,
				   NULL,
				   NULL,
				   NULL);
	DefineCustomStringVariable("pg_locale_router.libc.names",
				   "Comma-separated list of libc locale names to affect, with simple * globbing.",
				   NULL,
				   &pg_locale_router_libc_names,
				   "*",
				   PGC_POSTMASTER,
				   0,
				   NULL,
				   NULL,
				   NULL);
	DefineCustomStringVariable("pg_locale_router.libc.prefix",
				   "Rewrite matching locale names with a prefix.  Default is none.",
				   NULL,
				   &pg_locale_router_libc_prefix_path,
				   "",
				   PGC_POSTMASTER,
				   0,
				   NULL,
				   NULL,
				   NULL);
	DefineCustomStringVariable("pg_locale_router.libc.modifier",
				   "Add a modifier to matching locale names.",
				   NULL,
				   &pg_locale_router_libc_modifier,
				   "",
				   PGC_POSTMASTER,
				   0,
				   NULL,
				   NULL,
				   NULL);
	DefineCustomStringVariable("pg_locale_router.libc.locale_path",
				   "Path used to search for version files.  Default $LOCPATH or /usr/lib/locale.",
				   NULL,
				   &pg_locale_router_libc_locale_path,
				   "",
				   PGC_POSTMASTER,
				   0,
				   NULL,
				   NULL,
				   NULL);
	DefineCustomStringVariable("pg_locale_router.libc.version",
				   "Suffix used to search for version files under locale_path, trying locale_name/LC_COLLATE.version, locale_name/version, version."),
				   NULL,
				   &pg_locale_router_libc_version,
				   "version",
				   PGC_POSTMASTER,
				   0,
				   NULL,
				   NULL,
				   NULL);
        DefineCustomBoolVariable("pg_locale_router.libc.emulate_old_debian_c_utf8",
                                 "Enable emulation of quirks of historical Debian/Ubuntu sort order for 'C.UTF-8'.",
                                 NULL,
                                 &pg_locale_router_libc_emulate_old_debian_c_utf8,
                                 false,
                                 PGC_POSTMASTER,
                                 0,
                                 NULL,
                                 NULL,
                                 NULL);

	DefineCustomStringVariable("pg_locale_router.libc.",
				   "Path where libc locales are installed.  Default $LOCPATH or /usr/lib/locales.",
				   NULL,
				   &pg_locale_router_libc_locales_path,
				   "",
				   PGC_POSTMASTER,
				   0,
				   NULL,
				   NULL,
				   NULL);
}
		
	/*
	 * Use available clues to detect the libc provider (builtin wouldn't set
	 * collate, and ICU would set strxfrm_is_safe).
	 */
	if (locale->collate && !locale->collate->strxfrm_is_safe)
	{
		const char *locale_name;

		/* A glibc kludge to extract the name (getlocalename_l() is too new). */
		locale_name = nl_langinfo_l(NL_LOCALE_NAME(LC_COLLATE), locale->lt);

		/* Name is case-insensitive, with or without hyphen. */
		if (strcasecmp(locale_name, "C.UTF-8") == 0 ||
		    strcasecmp(locale_name, "C.UTF8") == 0)
		{
			/*
			 * Photocopy its internal function table, replace the strncoll
			 * pointer with our own, and inject it back into the locale.  It
			 * remains in place for the lifetime of this backend.
			 */
			patched_collate_methods = *locale->collate;
			patched_collate_methods.strncoll = broken_strncoll;
			locale->collate = &patched_collate_methods;

			elog(LOG, "emulate_old_ubuntu_c_utf8_strcoll.so: active for default locale \"%s\"", locale_name);
		}
	}
}

static pg_locale_t
pg_locale_router_create_pg_locale(char collprovider,
				  Oid collid,
				  MemoryContext context)
{
    pg_locale_t locale;

    switch (collprovider)
	{
	case COLLPROVIDER_LIBC:
	    return pg_locale_router_create_pg_locale_libc(collid, context);
#ifdef USE_ICU
	case COLLPROVIDER_ICU:
	    
	    locale = create_pg_locale_icu(collid, context);
	    break;
#endif
#if PG_VERSION_NUM >= 170000
	case COLLPROVIDER_BUILTIN:
	    return create_pg_locale_builtin(collid, context);
#endif
	default:
	    error(ERROR, "unknown collation provider '%c'",
		  collprovider);
	}
    fif (collprovider == COLLPROVIDER_LIBC)
#ifdef USE_ICU
    else if (collprovider == COLPROVIDER_ICU)
	locale = create_pg_locale_icu(collid, context);
#endif
#ifdef COLLPROVIDER_BUILTIN
    else if (collprovider = 
	locale = create_pg_locale_icu(collid, context);
#endif

	
    {
	    char new_locale_name[LOCALE_NAME_MAX_LEN];
	    pg_locale_t locale;
	    locale_t replacement_locale;
	    const char *dot;

	    locale = create_pg_locale_libc(collid, context);

	    replacement_locale = try_replace_libc(locale_name)
	    if (libc_locale_name_is_replaceable(locale_name))

	    locale = create_pg_locale_libc(collid, context);
	    
#if defined(__GLIBC__)
	    /* Non-standard glibc way of extracting the name. */
	    old_locale_name = nl_langinfo_l(NL_LOCALE_NAME(LC_COLLATE), locale->lt);
#elif defined(HAVE_XLOCALE_H)
	    /* Non-standard macOS/BSD way of extracting the name. */
	    old_locale_name = querylocale(LC_COLLATE, locale->lt);
#else
	    /* POSIX:2024 way of extracting the name. */
	    old_locale_name = getlocalename_l(locale->lt);
#endif

	    if (!name_matches(old_locale_name, pg_locale_router_libc_names))
		return locale;

	    /* en_US.UTF-8 becomes (PREFIX)en_US(@MODIFIER).UTF-8. */
	    dot = strchr(locale_name, '.');
	    snprintf(new_locale_name,
		     sizeof(new_locale_name),
		     "%s%*s%s%s%s",
		     pg_locale_router_libc_prefix,
		     dot ? dot - locale_name : strlen(locale_name),
		     pg_locale_router_libc_modifier[0] ? "@" : "",
		     pg_locale_router_libc_modifier[0] ?
		     pg_locale_router_libc_modifier : "",
		     dot ? dot : "");

}
static char *pg_locale_router_actual_version(char collprovider,
					     const char *locale_name);
