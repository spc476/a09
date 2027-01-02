/****************************************************************************
*
*   Code to output Color Basic code
*   Copyright (C) 2024 Sean Conner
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
* ---------------------------------------------------------------------
*
* CB: USR
*       entry:  FP0    - argument (no registers are defined)
*               VALTYP - type of argument
*       exit:   FP0    - result (no registers defined)
*
* ECB/DECB: USRn
*       entry:  X      - #FP0 ($004F) if passed number
*                        string descriptor if passed string
*               A      - 00 if number, 0xFF if string
*               B      - string length if A == 0xFF
*               VALTYP - same as A
*               FP0    - argument to USRn
*       exit:   FP0    - result (no registers defined)
*
****************************************************************************/

#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "a09.h"

/**************************************************************************

line length as text: 249
line # 0 .. 63999

10 DATA 123...
20 CLEAR200,8192:FORA=8192TO9001:READB:POKEA,B:NEXT
30 POKE275,hi:POKE276,lo
40 DEFUSR0=addr:DEFUSR1=addr...

options         starting line #
                string space
                increment
                add (via 'A09)
                
                .opt    basic usr label         ; CB    @ $0113
                .opt    basic defusr0 label     ; ECB   DEFUSRn=addr
                .opt    basic strspace 200
                .opt    basic line 10
                .opt    basic incr 10
                .opt    basic code 20
                
**************************************************************************/

struct format_basic
{
  int      idx;
  uint16_t cline;
  uint16_t dline;
  uint16_t incr;
  uint16_t strspace;
  uint16_t staddr;
  uint16_t usr;
  uint16_t defusr[10];
  bool     org;
  bool     init;
  bool     exec;
  char     buffer[249];
};

/**************************************************************************/

char const format_basic_usage[] =
        "\n"
        "BASIC format options:\n"
        OC "C line\t\tstarting line # for code (automatic after DATA)\n"
        OC "E\t\tinclude EXEC call\n"
        OC "L line\t\tstarting line # for DATA (default 10)\n"
        OC "N incr\t\tline increment (default 10)\n"
        OC "P size\t\tsize of string pool (default 200)\n"
        "\n";
        
/**************************************************************************/

static bool write_byte(struct a09 *a09,FILE *out,struct format_basic *basic,unsigned char byte)
{
  assert(a09   != NULL);
  assert(out   != NULL);
  assert(basic != NULL);
  
  a09->totalbytes++;
  if (a09->totalbytes > 65536uL)
    return message(a09,MSG_ERROR,"E0055: object size too large");
    
  int len = snprintf(&basic->buffer[basic->idx],sizeof(basic->buffer) - basic->idx,"%u,",byte);
  if ((unsigned)len > sizeof(basic->buffer) - basic->idx)
  {
    assert(basic->idx > 1);
    assert((unsigned)basic->idx <= sizeof(basic->buffer));
    fwrite(basic->buffer,1,basic->idx - 1,out);
    fputc('\n',out);
    basic->dline += basic->incr;
    basic->idx    = snprintf(basic->buffer,sizeof(basic->buffer),"%u DATA",basic->dline);
    assert((unsigned)basic->idx < sizeof(basic->buffer));
    len          = snprintf(&basic->buffer[basic->idx],basic->idx,"%u,",byte);
    assert((unsigned)(basic->idx + len) < sizeof(basic->buffer));
  }
  
  basic->idx += len;
  return true;
}

/**************************************************************************/

static bool fbasic_cmdline(struct a09 *a09,struct arg *arg,char c)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_BASIC);
  assert(arg                 != NULL);
  assert(c                   != '\0');
  
  struct format_basic *basic = a09->format.data;
  
  switch(c)
  {
    case 'C':
         if (!arg_uint16_t(&basic->cline,arg,0,63999u))
         {
           fprintf(stderr,OPT "C: line number must be between 1 and 63999\n");
           return false;
         }
         break;
         
    case 'E':
         basic->exec = true;
         break;
         
    case 'L':
         if (!arg_uint16_t(&basic->dline,arg,0,63999u))
         {
           fprintf(stderr,OPT "L: line number must be between 1 and 63999\n");
           return false;
         }
         break;
         
    case 'N':
         if (!arg_uint16_t(&basic->incr,arg,0,65535u))
         {
           fprintf(stderr,OPT "N: line increment must be between 1 and 65535\n");
           return false;
         }
         break;
         
    case 'P':
         if (!arg_uint16_t(&basic->strspace,arg,0,22*1024))
         {
           fprintf(stderr,OPT "P: string space must be between 0 and 22528\n");
           return false;
         }
         break;
         
    default:
         return false;
  }
  
  return true;
}

/**************************************************************************/

static bool fbasic_pass_start(struct a09 *a09,int pass)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_BASIC);
  assert((pass == 1) || (pass == 2));
  
  set_msfp(a09);
  if (pass == 2)
  {
    struct format_basic *basic = a09->format.data;
    if (!basic->init)
    {
      basic->idx = snprintf(basic->buffer,sizeof(basic->buffer),"%u DATA",basic->dline);
      basic->init = true;
    }
  }
  
  return true;
}

/**************************************************************************/

static bool fbasic_write(struct a09 *a09,struct opcdata *opd,void const *buffer,size_t len,bool instruction)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_BASIC);
  assert(opd                 != NULL);
  assert(opd->pass           == 2);
  assert(buffer              != NULL);
  (void)opd;
  (void)instruction;
  
  struct format_basic *basic = a09->format.data;
  unsigned char const *buf   = buffer;
  
  for (size_t i = 0 ; i < len ; i++)
    if (!write_byte(a09,a09->out,basic,buf[i]))
      return false;
    
  return true;
}

/**************************************************************************/

static bool fbasic__opt(struct a09 *a09,struct opcdata *opd,label *be)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_BASIC);
  assert(opd                 != NULL);
  assert(be                  != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  
  struct format_basic *basic = a09->format.data;
  struct value         val;
  
  if ((be->len != 5) && (memcmp(be->text,"BASIC",5) != 0))
    return true;
    
  if (opd->pass == 2)
  {
    label tmp;
    char c = skip_space(opd->buffer);
    read_label(opd->buffer,&tmp,c);
    upper_label(&tmp);
    
    if ((tmp.len == 3) && (memcmp(tmp.text,"USR",3) == 0))
    {
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      basic->usr = val.value;
    }
    
    else if ((tmp.len == 7) && (memcmp(tmp.text,"DEFUSR",6) == 0))
    {
      if (!isdigit(tmp.text[6]))
        return message(a09,MSG_ERROR,"E0087: option '%.*s' not supported",tmp.len,tmp.text);
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      basic->defusr[(size_t)(tmp.text[6] - '0')] = val.value;
    }
    
    else if ((tmp.len == 8) && (memcmp(tmp.text,"STRSPACE",8) == 0))
    {
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      basic->strspace = val.value;
    }
    
    else if ((tmp.len == 4) && (memcmp(tmp.text,"LINE",4) == 0))
    {
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      basic->dline = val.value;
      basic->idx   = snprintf(basic->buffer,sizeof(basic->buffer),"%u DATA",basic->dline);
    }
    
    else if ((tmp.len == 4) && (memcmp(tmp.text,"INCR",4) == 0))
    {
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      basic->incr = val.value;
    }
    
    else if ((tmp.len == 4) && (memcmp(tmp.text,"CODE",4) == 0))
    {
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      basic->cline = val.value;
    }
    
    else if ((tmp.len == 4) && (memcmp(tmp.text,"EXEC",4) == 0))
      basic->exec = true;
      
    else
      return message(a09,MSG_ERROR,"E0087: option '%.*s' not supported",tmp.len,tmp.text);
  }
  
  return true;
}

/**************************************************************************/

static bool fbasic_align(struct a09 *a09,struct opcdata *opd)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_BASIC);
  assert(opd                 != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  
  if (opd->pass == 2)
  {
    struct format_basic *basic = a09->format.data;
    
    for (size_t i = 0 ; i < opd->datasz ; i++)
      if (!write_byte(a09,a09->out,basic,0))
        return false;
  }
  return true;
}

/**************************************************************************/

static bool fbasic_end(struct a09 *a09,struct opcdata *opd)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_BASIC);
  assert(opd                 != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  
  if (opd->pass == 2)
  {
    struct format_basic *basic  = a09->format.data;
    bool                 defusr = false;
    
    if (!basic->org)
      return message(a09,MSG_ERROR,"E0039: missing value for ORG");
      
    fwrite(basic->buffer,1,basic->idx - 1,a09->out);
    fputc('\n',a09->out);
    
    if (basic->cline == 64000u)
      basic->cline = basic->dline + basic->incr;
      
    fprintf(
        a09->out,
        "%u CLEAR%u,%u:FORA=%uTO%u:READB:POKEA,B:NEXT",
        basic->cline,
        basic->strspace,
        (basic->staddr - 1) & 0xFFFF,
        basic->staddr,
        (a09->pc - 1) & 0xFFFF
    );
    
    if (basic->usr != 0)
      fprintf(a09->out,":POKE275,%u:POKE276,%u",basic->usr >> 8,basic->usr & 255);
      
    basic->idx = 0;
    
    for (size_t i = 0 ; i < 10 ; i++)
    {
      if (basic->defusr[i] != 0)
      {
        int len = snprintf(&basic->buffer[basic->idx],sizeof(basic->buffer) - basic->idx,":DEFUSR%zu=%u",i,basic->defusr[i]);
        assert((unsigned)(basic->idx + len) < sizeof(basic->buffer));
        basic->idx += len;
        defusr      = true;
      }
    }
    
    if (defusr)
    {
      if (basic->usr != 0)
        return message(a09,MSG_ERROR,"E0072: can't use USR and DEFUSRn at the same time");
        
      fwrite(basic->buffer,1,basic->idx,a09->out);
    }
    
    if (basic->exec)
    {
      if (!opd->value.defined)
        return message(a09,MSG_ERROR,"E0111: missing label on END directive");
      fprintf(a09->out,":EXEC%u",opd->value.value);
    }
    
    fputc('\n',a09->out);
  }
  
  return true;
}

/**************************************************************************/

static bool fbasic_org(struct a09 *a09,struct opcdata *opd)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_BASIC);
  assert(opd                 != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  
  struct format_basic *basic = a09->format.data;
  
  if (basic->org)
    return message(a09,MSG_ERROR,"E0104: BASIC format does not support multiple ORG directives");
    
  if (opd->pass == 2)
  {
    if (!basic->org)
      basic->staddr = opd->value.value;
    basic->org = true;
  }
  
  a09->pc = opd->value.value;
  return true;
}

/**************************************************************************/

static bool fbasic_rmb(struct a09 *a09,struct opcdata *opd)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_BASIC);
  assert(opd                 != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  
  if (opd->value.value == 0)
    return message(a09,MSG_ERROR,"E0099: Can't reserve 0 bytes of memory");
    
  if (opd->pass == 2)
  {
    struct format_basic *basic = a09->format.data;
    
    for (size_t i = 0 ; i < opd->value.value ; i++)
      if (!write_byte(a09,a09->out,basic,0))
        return false;
  }
  return true;
}

/**************************************************************************/

bool format_basic_init(struct a09 *a09)
{
  static struct format const callbacks =
  {
    .backend    = BACKEND_BASIC,
    .cmdline    = fbasic_cmdline,
    .pass_start = fbasic_pass_start,
    .pass_end   = fdefault_pass,
    .write      = fbasic_write,
    .opt        = fbasic__opt,
    .dp         = fdefault,
    .code       = fdefault,
    .align      = fbasic_align,
    .end        = fbasic_end,
    .org        = fbasic_org,
    .rmb        = fbasic_rmb,
    .setdp      = fdefault,
    .test       = fdefault__test,
    .tron       = fdefault,
    .troff      = fdefault,
    .Assert     = fdefault,
    .endtst     = fdefault,
    .Float      = freal__msfp,
    .fini       = fdefault_fini,
    .data       = NULL,
  };
  
  assert(a09 != NULL);
  
  struct format_basic *basic = malloc(sizeof(struct format_basic));
  if (basic != NULL)
  {
    basic->idx        = 0;
    basic->cline      = 64000u; /* no defined line number */
    basic->dline      = 10;
    basic->incr       = 10;
    basic->strspace   = 200;
    basic->staddr     = 0;
    basic->usr        = 0;
    basic->org        = false;
    basic->init       = false;
    basic->exec       = false;
    basic->buffer[0]  = '\0';
    a09->format       = callbacks;
    a09->format.data  = basic;
    memset(basic->defusr,0,sizeof(basic->defusr));
    
    symbol_find(a09,&(label){ .text = "__BIN__"    , .len =  7 })->value = 0;
    symbol_find(a09,&(label){ .text = "__RSDOS__"  , .len =  9 })->value = 0;
    symbol_find(a09,&(label){ .text = "__SREC__"   , .len =  8 })->value = 0;
    symbol_find(a09,&(label){ .text = "__BASIC__"  , .len =  9 })->value = 1;
    symbol_find(a09,&(label){ .text = "__DRAGON__" , .len = 10 })->value = 0;
    return true;
  }
  else
    return message(a09,MSG_ERROR,"E0046: out of memory");
}

/**************************************************************************/
