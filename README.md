# pg_locale_router

*EXPERIMENTAL*

This is the latest in a series of experimental attempts to deal with
[locale definition
changes](https://wiki.postgresql.org/wiki/Locale_data_changes) that
affect persistent data structures such as indexes.  It is based on
earlier attempts (see thread starting [at this
message](https://www.postgresql.org/message-id/flat/CA%2BhUKGJbRBbDHsp6erRpckDa41mH%2B0UHsTqd1MZSpZVi-mj55A%40mail.gmail.com#b1f9a913a2bb1507356383e38df6d234)).
Proposals for core PostgreSQL foundered on the difficulty of deciding
how to model versions at the DLL and catalog level.

This new attempt is an extension and doesn't require modifications to
core PostgreSQL.

It works by priming the collation cache with 'lazy' pg_locale_t
objects that figure out which version to route operations to if/when
they are first used.  This logical happens at backend startup and then
again when DATABASE or COLLATION objects are modified with DLL
commands:

* ALTER COLLATION name REFRESH VERSION
* ALTER DATABASE REFRESH COLLATION VERSION
* UPDATE pg_collation ...
* UPDATE pg_database ...

## libc

Support for versioned POSIX locales is only available on Linux/glibc
(where PostgreSQL uses gnu_get_libc_version() in [dat]collversion) and
FreeBSD (where querylocale() is used).  The only other system where we
have locale version is Windows, but I don't know how to port old
locales on that OS.

### Straight-forward case: locale names are used directly

* If the locale name ends in an explicit modifier "@v" + collversion
  then the local name is used directly.  This is called a "pinned"
  locale version, but it is not recommended because it requires
  manually modifying the system catalogues when you eventually want to
  move to another version.
  
* 

* glibc: If [dat]collversion matches an optional version meta-data
  file (an invention of the author of this extension due to lack of
  [something better in
  POSIX](https://www.mail-archive.com/austin-group-l@opengroup.org/msg12849.html)
  in POSIX), there is no meta-data file (commonly expected case) and
  [dat]collversion matches gnu_get_libc_version(), then the locale
  name is used without adjustment.

* FreeBSD: If [dat]collversion matches querylocale(LC_VERSION_MASK |
  LC_COLLATE|MASK, locale) (a better invention of the author of this
  extension), then the locale name is used without adjustment.

### About version meta-data files for glibc systems

Version meta-data files are not normally needed for system-provided
locales.  However, if you've pointed LOCPATH somewhere that contains
alien/old locale definitions recompiled for this system's localedef
and you *don't* want to append version modifiers to all the locale
names, version meta-data files are needed to prevent warnings about
[dat]collversion mismatch.

Version meta-data files are probed for at
$LOCPATH/locale_name/version, using /usr/lib/locale if LOCPATH is not
set.  Their verbatim contents is used instead of
gnu_get_libc_version(), if present.

For example, locale name "en_US.UTF-8" with collversion = "2.27" would
use the bare locale name if gnu_get_libc_version() returns "2.27" or a
file $LOCPATH/en_US.UTF-8/version exists and contains "2.27".

### Searching for a versioned replacement

If the above tests fail, the extension tries to find a variant of the
locale using a modifier.

* By default, it tries appending "@v" + [dat]collversion.  This layout
  requires no version meta-data files for glibc, since the modifier
  contains all the information we need.

  (See the shell scripts provided to fetch and build such locale
  definitions for some common systems.)

* If you don't want to use modifiers like "@v2.27", you can define a
  mapping to custom modifiers instead:

  > pg_locale_router.libc.modifier_versions = '@ubuntu18=2.27, @ubuntu22=2.35'

  This may be useful if you want to make it clear that locales came
  from an alien distribution using friendlier nicknames.

  Note: if you want to consider glibc 2.35 shipped by Ubuntu as
  distinct from glibc 2.35 shipped by RHEL (warning: distributions are
  known to patch locale definition files for various murky reasons),
  then it might be preferable to use eg "ubuntu18" as the version
  string itself.  Unfortunately it is beyond the power of this extension to change the way that 

you might instead prefer to use strings like "ubuntu18" as the
  version string itself (via version meta-data files), and reserve
  bare glibc versions of the type that PostgreSQL itself makes for
  "native" locale definitions.

* Otherwise it searches for all possible the 

If the above test failed, the extension tries appending the modifier
"@v" + [dat]collversion to the locale name and applying the same test.

This simple scheme may be best if compiling historical versions of
locale from the same OS/distribution.  (See build_locale_*.sh scripts
for examples of how to fetch and compile locales.)

If that also fails, an attempt is made to find a modifier that
  satisfies [dat]collversion.  The mapping between modifiers and
  [dat]collversion qcan be either explicitly configured or discovered.

Explicit custom modifier names require more configuration, but may be
better if compiling locale definitions from a different
OS/distribution.

3.1.  Explicit configuration in postgresql.conf:


This approach doesn't make any assumptions about file system layout,
but the information doesn't travel with the locale definitions it
describes (something that would be highly desirable if they were
installed with packages).

3.2.  By scanning for available locales using "locale -a".  This is
enough for FreeBSD, which can probe candidates with querylocale()
until it finds a version match.

3.3.  By assuming that each locale has a subdirectory and stating
where they can be found.  This is required for glibc, and means that
you can't use its compact "locale-archive" format that puts all
locales into one file.  The options required are:

> pg_locale_router.libc.locale_search_path = /usr/lib/locale
> pg_locale_router.libc.version_file = version

For example, with the above configuration, a search for "en_US.UTF-8"
with collversion = "2.27" would be mapped to "en_US.UTF-8@ubuntu18" if
"/usr/lib/locale/en_US.UTF-8@ubuntu18/version" contains "2.27".

## icu








If [dat]collversion is 

This doesn't solve the problem that PostgreSQL doesn't know which
database objects (primarily indexes) need to be rebuilt or checked
(primarily with amcheck), but it does allow the older version to
continue to be used after the underlying OS is upgraded/changed or
PostgreSQL is linked to a newer ICU version.

PostgreSQL is linked to a newer ICU version.

put the choice of which version
to use in the hands of the database administrator.  The goal is to
allow the operating system or linked ICU version to be changed
independently, without forcing the new version to be used immediately.

When a collation is used for the first time, it tries to find a
version of the locale that corresponds to the current datcollversion
(default for a DATABASE) or collversion (COLLATION).  That works as
follows:

* for POSIX (provider = libc) locales, if collversion doesn't match gnu_get_libc_version() (glibc systems) or querylocale() (FreeBSD systems), it tries to open locale_name@COLLVERSION instead
* for ICU (provider = icu), if the linked ICU reports a version that differs, it queries a set of other ICU libraries that it opens dynamically to find a match

If those approaches fail, it logs warnings similar to PostgreSQL's
normal warnings about version mismatch, but continues to operate.

The glibc locale "C.UTF-8" presents a special difficult when migrating
from old Ubuntu and Debian systems that shipped a defective LC_COLLATE
definition that cannot be matched by modern glibc for internal
technical reasons.  A special emulation can be activated with:

> pg_locale_router.libc.rules = 'C.UTF-8=emulate_historical_debian, C.utf8=emulate_historical_debian'



Suitable POSIX locale definitions and ICU versions should ideally be
provided by carefully maintained packages.  Scripts are also provided
to fetch and build them on a couple of Linux distributions.  In the case of glibc, these can either be mixed in with the default 

