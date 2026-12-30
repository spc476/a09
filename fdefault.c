/****************************************************************************
*
*   Code to provide default (nul) behavior for backends.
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

#include <stdlib.h>
#include <string.h>

#include "a09.h"

/**************************************************************************/

bool fdefault_cmdline(struct a09 *a09,struct arg *arg,char c)
{
  (void)a09;
  (void)arg;
  (void)c;
  return false;
}

/**************************************************************************/

bool fdefault_pass(struct a09 *a09,int pass)
{
  (void)a09;
  (void)pass;
  return true;
}

/**************************************************************************/

bool fdefault(struct a09 *a09,struct opcdata *opd)
{
  (void)a09;
  (void)opd;
  return true;
}

/**************************************************************************/

bool fdefault_write(
        struct a09     *a09,
        struct opcdata *opd,
        void const     *buffer,
        size_t          len,
        bool            instruction
)
{
  assert(a09       != NULL);
  assert(opd       != NULL);
  assert(opd->pass == 2);
  assert(buffer    != NULL);
  (void)opd;
  (void)instruction;
  
  a09->totalbytes += len;
  if (a09->totalbytes > 65536uL)
    return message(a09,MSG_ERROR,"E0055: object size too large");
  
  if (fwrite(buffer,1,len,a09->out) != len)
  {
    if (ferror(a09->out))
      return message(a09,MSG_ERROR,"E0040: failed writing object file");
    else
      return message(a09,MSG_ERROR,"E0041: truncated output to object file");
  }
  return true;
}

/**************************************************************************/

bool fdefault__opt(struct a09 *a09,struct opcdata *opd,label *tmp)
{
  (void)a09;
  (void)opd;
  (void)tmp;
  return true;
}

/**************************************************************************/

bool fdefault__test(struct a09 *a09,struct opcdata *opd)
{
  assert(a09 != NULL);
  assert(opd != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  
  print_list(a09,opd,false);
  
  while(!feof(a09->in))
  {
    struct opcode const *op;
    label                label;
    char                 c;
    
    if (!read_line(a09,a09->in,&a09->inbuf))
      return false;
      
    a09->lnum++;
    print_list(a09,opd,false);
    
    parse_label(&label,&a09->inbuf,a09,opd->pass);
    c = skip_space(&a09->inbuf);
    if (isEOL(c))
      continue;
      
    a09->inbuf.ridx--;
    if (!parse_op(&a09->inbuf,&op))
      return message(a09,MSG_ERROR,"E0003: unknown opcode");
    if (memcmp(op->name,".ENDTST",8) == 0)
      return true;
  }
  return message(a09,MSG_ERROR,"E0010: unexpected end of input");
}

/**************************************************************************/

bool fdefault_fini(struct a09 *a09)
{
  assert(a09 != NULL);
  
  /*-----------------------------------------------------------------------
  ; The bin backend uses fmt->data as a flag, NOT a pointer, so we have to
  ; special case this here.  Sigh.
  ;------------------------------------------------------------------------*/
  
  if (a09->format.data != NULL)
    if (a09->format.data != &a09->format)
      free(a09->format.data);
  return true;
}

/**************************************************************************/
