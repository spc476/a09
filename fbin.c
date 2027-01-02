/****************************************************************************
*
*   Code to support the bin (binary) output format
*   Copyright (C) 2023 Sean Conner
*
*   This program is free software: you can redistribute it and/or modify
*   it under the terms of the GNU General Public License as published by
*   the Free Software Foundation, either version 3 of the License, or
*   (at your option) any later version.
*
*   This program is distributed in the hope that it will be useful,
*   but WITHOUT ANY WARRANTY; without even the implied warranty of
*   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*   GNU General Public License for more details.
*
*   You should have received a copy of the GNU General Public License
*   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*
*   Comments, questions and criticisms can be sent to: sean@conman.org
*
****************************************************************************/

#include <string.h>
#include <errno.h>
#include <assert.h>

#include "a09.h"

/**************************************************************************/

char const format_bin_usage[] = "";

/**************************************************************************/

static bool fbin_align(struct a09 *a09,struct opcdata *opd)
{
  assert(a09 != NULL);
  assert(opd != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  assert(a09->format.backend == BACKEND_BIN);
  
  if (opd->pass == 2)
    if (fseek(a09->out,opd->datasz,SEEK_CUR) == -1)
      return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
      
  return true;
}

/**************************************************************************/

static bool fbin_org(struct a09 *a09,struct opcdata *opd)
{
  assert(a09 != NULL);
  assert(opd != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  assert(a09->format.backend == BACKEND_BIN);
  
  if (opd->pass == 2)
  {
    /*-------------------------------------------------------------------
    ; format->data is being used as a flag to do seeks *after* the first
    ; write to the output file.  That is all.  (Why yes, I did question this
    ; when I came across this to make a change, and found out the hard way
    ; what I was doing back in the past).
    ;--------------------------------------------------------------------*/
    
    if (a09->format.data)
    {
      long int delta = opd->value.value - a09->pc;
      if (fseek(a09->out,delta,SEEK_CUR) == -1)
        return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
    }
    a09->format.data = &a09->format;
  }
  
  a09->pc = opd->value.value;
  return true;
}

/**************************************************************************/

static bool fbin_rmb(struct a09 *a09,struct opcdata *opd)
{
  assert(a09 != NULL);
  assert(opd != NULL);
  assert((opd->pass == 1 ) || (opd->pass == 2));
  assert(a09->format.backend == BACKEND_BIN);
  
  if (opd->pass == 2)
  {
    if (opd->value.value == 0)
      return message(a09,MSG_ERROR,"E0099: Can't reserve 0 bytes of memory");
    if (fseek(a09->out,opd->value.value,SEEK_CUR) == -1)
      return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
  }
  return true;
}

/**************************************************************************/

static bool fbin_pass_start(struct a09 *a09,int pass)
{
  assert(a09                 != NULL);
  assert(a09->format.backend == BACKEND_BIN);
  (void)pass;
  return set_ieee(a09);
}

/**************************************************************************/

static bool fbin_pass_end(struct a09 *a09,int pass)
{
  assert(a09                 != NULL);
  assert(a09->format.backend == BACKEND_BIN);
  assert((pass == 1) || (pass == 2));
  
  if (pass == 2)
  {
    long len = ftell(a09->out);
    if (len == -1)
      return message(a09,MSG_ERROR,"E0042: %s: '%s'",a09->infile,strerror(errno));
    if (len > 65536L)
      return message(a09,MSG_ERROR,"E0055: object size too large");
  }
  
  return true;
}

/**************************************************************************/

bool format_bin_init(struct a09 *a09)
{
  static struct format const callbacks =
  {
    .backend    = BACKEND_BIN,
    .cmdline    = fdefault_cmdline,
    .pass_start = fbin_pass_start,
    .pass_end   = fbin_pass_end,
    .write      = fdefault_write,
    .opt        = fdefault__opt,
    .dp         = fdefault,
    .code       = fdefault,
    .align      = fbin_align,
    .end        = fdefault,
    .org        = fbin_org,
    .rmb        = fbin_rmb,
    .setdp      = fdefault,
    .test       = fdefault__test,
    .tron       = fdefault,
    .troff      = fdefault,
    .Assert     = fdefault,
    .endtst     = fdefault,
    .Float      = freal__ieee,
    .fini       = fdefault_fini,
    .data       = NULL,
  };
  
  assert(a09 != NULL);
  a09->format      = callbacks;
  a09->format.data = NULL;
  
  symbol_find(a09,&(label){ .text = "__BIN__"    , .len =  7 })->value = 1;
  symbol_find(a09,&(label){ .text = "__RSDOS__"  , .len =  9 })->value = 0;
  symbol_find(a09,&(label){ .text = "__SREC__"   , .len =  8 })->value = 0;
  symbol_find(a09,&(label){ .text = "__BASIC__"  , .len =  9 })->value = 0;
  symbol_find(a09,&(label){ .text = "__DRAGON__" , .len = 10 })->value = 0;
  
  return true;
}

/**************************************************************************/
