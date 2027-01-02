/****************************************************************************
*
*   Code to support the Coco BASIC format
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
* --------------------------------------------------------------------
*
*       Offset: Type:   Value:
*       0       byte    0       ; data block - multiple allowed
*       1:2     word    LENGTH
*       3:4     word    LOAD
*       5-xxx   byte[]  DATA LENGTH in size
*
*       0       byte    255     ; exec block - one at end of file
*       1:2     word    0
*       3:4     word    EXEC address
*
****************************************************************************/

#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>

#include "a09.h"

struct format_rsdos
{
  char     *basicf;
  char     *name;
  long      section_hdr;
  long      section_start;
  uint16_t  entry;
  uint16_t  line;
  uint16_t  strspace;
  uint16_t  staddr;
  uint16_t  usr;
  uint16_t  defusr[10];
  bool      endf;
  bool      exec;
};

/**************************************************************************/

char const format_rsdos_usage[] =
        "\n"
        "RSDOS format options:\n"
        OC "B file\t\tfilename for BASIC code output\n"
        OC "E\t\tinclude EXEC call\n"
        OC "L line\t\tstarting line # (default 10)\n"
        OC "N file\t\tfilename for RSDOS\n"
        OC "P size\t\tsize of string pool (default 200)\n";
        
/**************************************************************************/

static bool update_section_size(struct a09 *a09,struct opcdata *opd)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_RSDOS);
  assert(opd                 != NULL);
  (void)opd;
  
  struct format_rsdos *format = a09->format.data;
  unsigned char        datasize[2];
  long                 pos;
  long                 size;
  
  pos = ftell(a09->out);
  if (pos == -1)
    return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
  if (pos < format->section_start)
    return message(a09,MSG_ERROR,"E0054: Internal error---no header written?");
  size = pos - format->section_start;
  if (size == 0)
  {
    if (fseek(a09->out,format->section_hdr,SEEK_SET) == -1)
      return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
    return true;
  }
  if (fseek(a09->out,format->section_hdr + 1,SEEK_SET) == -1)
    return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
  datasize[0] = size >> 8;
  datasize[1] = size & 255;
  if (fwrite(datasize,1,2,a09->out) != 2)
    return message(a09,MSG_ERROR,"E0040: failed writing object file");
  if (fseek(a09->out,pos,SEEK_SET) == -1)
    return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
  return true;
}

/**************************************************************************/

static bool block_zero_write(
        struct a09     *a09,
        struct opcdata *opd,
        uint16_t        bsize
)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_RSDOS);
  assert(opd                 != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  
  struct format_rsdos *format = a09->format.data;
  
  if (opd->pass == 2)
  {
    /*----------------------------------------------------------------------
    ; If the alignment is less than the RSDOS program header size, then just
    ; pad out the current code segment with 0.  Otherwise, end the current
    ; code segment and start a new one, to save space in the executable.
    ;-----------------------------------------------------------------------*/
    
    if (bsize < 6)
    {
      if (fseek(a09->out,bsize,SEEK_CUR) == -1)
        return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
    }
    else
    {
      unsigned char hdr[5];
      long          pos;
      uint16_t      addr;
      
      if (!update_section_size(a09,opd))
        return false;
        
      pos    = ftell(a09->out);
      addr   = a09->pc + bsize;
      hdr[0] = 0;
      hdr[1] = 0;
      hdr[2] = 0;
      hdr[3] = addr >>   8;
      hdr[4] = addr &  255;
      
      if (fwrite(hdr,1,sizeof(hdr),a09->out) != sizeof(hdr))
        return message(a09,MSG_ERROR,"E0040: failed writing object file");
      format->section_hdr   = pos;
      format->section_start = ftell(a09->out);
    }
  }
  
  return true;
}

/**************************************************************************/

static bool frsdos_cmdline(struct a09 *a09,struct arg *arg,char c)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_RSDOS);
  assert(arg                 != NULL);
  assert(c                   != '\0');
  
  struct format_rsdos *format = a09->format.data;
  
  switch(c)
  {
    case 'B':
         if ((format->name = arg_arg(arg)) == NULL)
         {
           fprintf(stderr,OPT "B: missing file name\n");
           return false;
         }
         break;
         
    case 'E':
         format->exec = true;
         break;
         
    case 'L':
         if (!arg_uint16_t(&format->line,arg,0,63999u))
         {
           fprintf(stderr,OPT "L: line number must be between 1 and 63999\n");
           return false;
         }
         break;
         
    case 'N':
         if ((format->basicf = arg_arg(arg)) == NULL)
         {
           fprintf(stderr,OPT "N: missing file name\n");
           return false;
         }
         break;
         
    case 'P':
         if (!arg_uint16_t(&format->strspace,arg,0,22*1024))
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

static bool frsdos_pass_start(struct a09 *a09,int pass)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_RSDOS);
  assert((pass == 1) || (pass == 2));
  
  set_msfp(a09);
  
  if (pass == 2)
  {
    unsigned char        hdr[5] = {0};
    struct format_rsdos *format = a09->format.data;
    format->section_hdr         = ftell(a09->out);
    
    if (format->section_hdr == -1)
      return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
    if (fwrite(hdr,1,sizeof(hdr),a09->out) != sizeof(hdr))
    {
      if (ferror(a09->out))
        return message(a09,MSG_ERROR,"E0040: failed writing object file");
      else
        return message(a09,MSG_ERROR,"E0041: truncated output to object file");
    }
    format->section_start = ftell(a09->out);
    if (format->section_start == -1)
      return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
  }
  
  return true;
}

/**************************************************************************/

static bool frsdos_pass_end(struct a09 *a09,int pass)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_RSDOS);
  assert((pass == 1) || (pass == 2));
  
  if (pass == 2)
  {
    struct format_rsdos *format = a09->format.data;
    if (!format->endf)
    {
      unsigned char hdr[5];
      
      hdr[0] = 0xFF;
      hdr[1] = 0;
      hdr[2] = 0;
      hdr[3] = 0;
      hdr[4] = 0;
      
      if (fwrite(hdr,1,sizeof(hdr),a09->out) != sizeof(hdr))
      {
        if (ferror(a09->out))
          return message(a09,MSG_ERROR,"E0040: failed writing object file");
        else
          return message(a09,MSG_ERROR,"E0041: truncated output to object file");
      }
    }
  }
  
  return true;
}

/**************************************************************************/

static bool frsdos__opt(struct a09 *a09,struct opcdata *opd,label *be)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_RSDOS);
  assert(opd                 != NULL);
  assert(be                  != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  
  struct format_rsdos *format = a09->format.data;
  struct value         val;
  
  if ((be->len != 5) && (memcmp(be->text,"BASIC",5) != 0))
    return true;
    
  if (opd->pass == 2)
  {
    label tmp;
    char  c = skip_space(opd->buffer);
    read_label(opd->buffer,&tmp,c);
    upper_label(&tmp);
    
    if ((tmp.len == 3) && (memcmp(tmp.text,"USR",3) == 0))
    {
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      format->usr = val.value;
    }
    
    else if ((tmp.len == 7) && (memcmp(tmp.text,"DEFUSR",6) == 0))
    {
      if (!isdigit(tmp.text[6]))
        return message(a09,MSG_ERROR,"E0087: option '%.*s' not supported",tmp.len,tmp.text);
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      format->defusr[(size_t)(tmp.text[6] - '0')] = val.value;
    }
    
    else if ((tmp.len == 8) && (memcmp(tmp.text,"STRSPACE",8) == 0))
    {
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      format->strspace = val.value;
    }
    
    else if ((tmp.len == 4) && (memcmp(tmp.text,"LINE",4) == 0))
    {
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      format->line = val.value;
    }
    
    else if ((tmp.len == 4) && (memcmp(tmp.text,"INCR",4) == 0))
      return true;
      
    else if ((tmp.len == 4) && (memcmp(tmp.text,"CODE",4) == 0))
    {
      if (!expr(&val,a09,opd->buffer,opd->pass))
        return false;
      format->line = val.value;
    }
    
    else if ((tmp.len == 4) && (memcmp(tmp.text,"EXEC",4) == 0))
      format->exec = true;
      
    else
      return message(a09,MSG_ERROR,"E0087: option '%.*s' not supported",tmp.len,tmp.text);
  }
  
  return true;
}

/**************************************************************************/

static bool frsdos_align(struct a09 *a09,struct opcdata *opd)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_RSDOS);
  assert(opd                 != NULL);
  
  return block_zero_write(a09,opd,opd->datasz);
}

/**************************************************************************/

static bool frsdos_end(struct a09 *a09,struct opcdata *opd)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_RSDOS);
  assert(opd                 != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  
  if (opd->pass == 2)
  {
    struct format_rsdos *format = a09->format.data;
    unsigned char        hdr[5];
    
    if (format->endf)
      return message(a09,MSG_ERROR,"E0056: END section already written");
      
    if (!update_section_size(a09,opd))
      return false;
      
    hdr[0] = 0xFF;
    hdr[1] = 0;
    hdr[2] = 0;
    
    if (!opd->value.defined)
    {
      if (format->exec)
        return message(a09,MSG_ERROR,"E0111: missing label on END directive");
      hdr[3] = 0;
      hdr[4] = 0;
    }
    else
    {
      hdr[3] = opd->value.value >>   8;
      hdr[4] = opd->value.value &  255;
    }
    
    if (fwrite(hdr,1,sizeof(hdr),a09->out) != sizeof(hdr))
      return message(a09,MSG_ERROR,"E0040: failed writing object file");
    format->endf = true;
    
    if (format->name != NULL)
    {
      bool    defusr = false;
      char    buffer[249];
      char    rsdfn[16];
      size_t  idx;
      FILE   *basic;
      
      if (format->basicf == NULL)
      {
        char const *p = strrchr(a09->outfile,*DS);
        if (p == NULL)
          p = a09->outfile;
        format->basicf = rsdfn;
        
        for ( idx = 0 ; (p[idx] != '\0') && (idx < sizeof(rsdfn)-1) ; idx++)
        {
          if (p[idx] == '.')
            format->basicf[idx] = '/';
          else
            format->basicf[idx] = p[idx];
        }
        format->basicf[idx] = '\0';
      }
      
      for (idx = 0 ; format->basicf[idx] != '\0'; idx++)
        format->basicf[idx] = toupper(format->basicf[idx]);
        
      idx = snprintf(
          buffer,
          sizeof(buffer),
          "%u CLEAR%u,%u:LOADM\"%s\"",
          format->line,
          format->strspace,
          (format->entry - 1) & 0xFFFF,
          format->basicf
      );
      assert(idx < sizeof(buffer));
      
      if (format->usr != 0)
      {
        idx += snprintf(&buffer[idx],sizeof(buffer) - idx,":POKE275,%u:POKE276,%u",format->usr >> 8,format->usr & 255);
        assert(idx < sizeof(buffer));
      }
      
      for (size_t i = 0 ; i < 10 ; i++)
      {
        if (format->defusr[i] != 0)
        {
          idx += snprintf(&buffer[idx],sizeof(buffer) - idx,":DEFUSR%zu=%u",i,format->defusr[i]);
          assert(idx < sizeof(buffer));
          defusr = true;
        }
      }
      
      if (defusr && (format->usr != 0))
        return message(a09,MSG_ERROR,"E0072: can't use USR and DEFUSRn at the same time");
        
      if (format->exec)
      {
        idx += snprintf(&buffer[idx],sizeof(buffer) - idx,":EXEC%u",opd->value.value);
        assert(idx < sizeof(buffer));
      }
      
      basic = fopen(format->name,"w");
      if (basic == NULL)
        return message(a09,MSG_ERROR,"E0070: %s: %s",format->basicf,strerror(errno));
      fwrite(buffer,1,idx,basic);
      fputc('\n',basic);
      fclose(basic);
    }
  }
  
  return true;
}

/**************************************************************************/

static bool frsdos_org(struct a09 *a09,struct opcdata *opd)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_RSDOS);
  assert(opd                 != NULL);
  assert((opd->pass == 1) || (opd->pass == 2));
  
  if (opd->pass == 2)
  {
    struct format_rsdos *format = a09->format.data;
    long                 pos;
    unsigned char        hdr[5];
    
    if (opd->value.value < format->entry)
      format->entry = opd->value.value;
      
    if (!update_section_size(a09,opd))
      return false;
      
    pos = ftell(a09->out);
    if (pos == -1)
      return message(a09,MSG_ERROR,"E0038: %s",strerror(errno));
      
    hdr[0] = 0;
    hdr[1] = 0;
    hdr[2] = 0;
    hdr[3] = opd->value.value >>   8;
    hdr[4] = opd->value.value &  255;
    
    if (fwrite(hdr,1,sizeof(hdr),a09->out) != sizeof(hdr))
      return message(a09,MSG_ERROR,"E0040: failed writing object file");
      
    format->section_hdr   = pos;
    format->section_start = ftell(a09->out);
  }
  
  a09->pc = opd->value.value;
  return true;
}

/**************************************************************************/

static bool frsdos_rmb(struct a09 *a09,struct opcdata *opd)
{
  assert(a09                 != NULL);
  assert(a09->format.data    != NULL);
  assert(a09->format.backend == BACKEND_RSDOS);
  assert(opd                 != NULL);
  
  if (opd->value.value == 0)
    return message(a09,MSG_ERROR,"E0099: Can't reserve 0 bytes of memory");
  return block_zero_write(a09,opd,opd->value.value);
}

/**************************************************************************/

bool format_rsdos_init(struct a09 *a09)
{
  static struct format const callbacks =
  {
    .backend    = BACKEND_RSDOS,
    .cmdline    = frsdos_cmdline,
    .pass_start = frsdos_pass_start,
    .pass_end   = frsdos_pass_end,
    .write      = fdefault_write,
    .opt        = frsdos__opt,
    .dp         = fdefault,
    .code       = fdefault,
    .align      = frsdos_align,
    .end        = frsdos_end,
    .org        = frsdos_org,
    .rmb        = frsdos_rmb,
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
  
  struct format_rsdos *data = malloc(sizeof(struct format_rsdos));
  if (data != NULL)
  {
    data->basicf        = NULL;
    data->name          = NULL;
    data->section_hdr   = 0;
    data->section_start = 0;
    data->entry         = 65535u;
    data->line          = 10;
    data->strspace      = 200;
    data->staddr        = 0;
    data->usr           = 0;
    data->endf          = false;
    data->exec          = false;
    a09->format         = callbacks;
    a09->format.data    = data;
    memset(data->defusr,0,sizeof(data->defusr));
    
    symbol_find(a09,&(label){ .text = "__BIN__"    , .len =  7 })->value = 0;
    symbol_find(a09,&(label){ .text = "__RSDOS__"  , .len =  9 })->value = 1;
    symbol_find(a09,&(label){ .text = "__SREC__"   , .len =  8 })->value = 0;
    symbol_find(a09,&(label){ .text = "__BASIC__"  , .len =  9 })->value = 0;
    symbol_find(a09,&(label){ .text = "__DRAGON__" , .len = 10 })->value = 0;
    
    return true;
  }
  else
    return message(a09,MSG_ERROR,"E0046: out of memory");
}

/**************************************************************************/
