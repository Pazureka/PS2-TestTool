#ifndef IOP_IRX_IMPORTS_H
#define IOP_IRX_IMPORTS_H
#include <irx.h>
#include <loadcore.h>
#include <secrman.h>
#include <sifcmd.h>
#include <sio2man.h>
#include <sysclib.h>
#include <thbase.h>
#undef secrman_IMPORTS_start
#define secrman_IMPORTS_start DECLARE_IMPORT_TABLE(secrman, 1, 1)
#endif
