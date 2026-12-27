#include "files.h"

namespace i2m {
#include "site_files.inc"
const SiteFile* siteFiles(size_t* n) { *n = sizeof FILES / sizeof FILES[0]; return FILES; }
}  // namespace i2m
