/****************************************************************************
*
*   Main program for as09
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
#include <stdlib.h>
#include <stdarg.h>
#include <limits.h>
#include <errno.h>
#include "a09.h"

/**************************************************************************
* Checking assumptions at compile time.  Technique from
* https://jorenar.com/blog/less-known-c#compile-time-assumption-checking-using-enums
***************************************************************************/

enum
{
  BYTE_ADDRESSABILITY = 1 / (CHAR_BIT         == 8),
  TWOS_COMPLEMENT     = 1 / (SCHAR_MIN        == -128),
  IEEE_754_FLOAT      = 1 / (sizeof(uint32_t) == sizeof(float)),
  IEEE_754_DOUBLE     = 1 / (sizeof(uint64_t) == sizeof(double)),
};

/**************************************************************************/

char const MSG_DEBUG[]   = "debug";
char const MSG_WARNING[] = "warning";
char const MSG_ERROR[]   = "error";

/**************************************************************************/

bool labeled(struct opcdata *opd)
{
  assert(opd       != NULL);
  assert(opd->pass == 2);
  assert(opd->a09  != NULL);
  
  if (opd->a09->lastsym == NULL)
    return false;
  if (opd->a09->lastsym->type != SYM_ADDRESS)
    return false;
  if (opd->a09->lastsym->value == opd->a09->pc)
    return true;
  return false;
}

/**************************************************************************/

static bool check_warning_tag(struct a09 *a09,char const *tag,div_t *pres)
{
  assert(a09  != NULL);
  assert(tag  != NULL);
  assert(pres != NULL);
  
  if ((tag[0] == 'W') && isdigit(tag[1]) && isdigit(tag[2]) && isdigit(tag[3]) && isdigit(tag[4]) && !isdigit(tag[5]))
  {
    assert(sizeof(a09->nowarn) < INT_MAX);
    int num = (tag[1] - '0') * 1000
            + (tag[2] - '0') *  100
            + (tag[3] - '0') *   10
            + (tag[4] - '0');
    *pres   = div(num,CHAR_BIT);
    
    assert(pres->quot >= 0);
    assert(pres->quot <  (int)(sizeof(a09->nowarn)));
    assert(pres->rem  >= 0);
    assert(pres->rem  <  CHAR_BIT);
    
    return true;
  }
  else
    return message(a09,MSG_ERROR,"E0012: invalid warning '%s'",tag);
}

/**************************************************************************/

bool enable_warning(struct a09 *a09,char const *tag)
{
  div_t res;
  
  assert(a09 != NULL);
  assert(tag != NULL);
  
  if (!check_warning_tag(a09,tag,&res))
    return false;
  a09->nowarn[res.quot] &= (~(1 << res.rem));
  return true;
}

/**************************************************************************/

bool disable_warning(struct a09 *a09,char const *tag)
{
  div_t res;
  
  assert(a09 != NULL);
  assert(tag != NULL);
  
  if (!check_warning_tag(a09,tag,&res))
    return false;
  a09->nowarn[res.quot] |= 1 << res.rem;
  return true;
}

/**************************************************************************/

bool message(struct a09 *a09,char const *restrict tag,char const *restrict fmt,...)
{
  assert(a09 != NULL);
  assert(tag != NULL);
  assert(fmt != NULL);
  assert(
             ((tag == MSG_WARNING) && (fmt[0] == 'W'))
          || ((tag == MSG_ERROR)   && (fmt[0] == 'E'))
          || ((tag == MSG_DEBUG))
        );
        
  va_list ap;
  
  /*-----------------------------------------------------------------------
  ; a few cases where this is called during command line parocessing, so if
  ; the input file isn't defined, just bail right now.
  ;------------------------------------------------------------------------*/
  
  if (a09->infile == NULL)
    return tag == MSG_ERROR ? false : true;
    
  if ((tag == MSG_DEBUG) && !a09->debug)
    return true;
    
  if (fmt[0] == 'W')
  {
    div_t res;
    bool  rc = check_warning_tag(a09,fmt,&res);
    assert(rc);
    (void)rc;
    if ((a09->nowarn[res.quot] & (1 << res.rem)))
      return true;
    else
      a09->warning = true;
  }
  
  if (a09->lnum > 0)
    fprintf(stderr,"%s:%zu: %s: ",a09->infile,a09->lnum,tag);
  else
    fprintf(stderr,"%s: %s: ",a09->infile,tag);
  va_start(ap,fmt);
#if defined(__clang__)
#  pragma clang diagnostic push "-Wformat-nonliteral"
#  pragma clang diagnostic ignored "-Wformat-nonliteral"
#endif
  vfprintf(stderr,fmt,ap);
#if defined(__clang__)
#  pragma clang diagnostic pop "-Wformat-nonliteral"
#endif
  va_end(ap);
  fprintf(stderr,"\n");
  a09->error = tag == MSG_ERROR;
  return !a09->error;
}

/**************************************************************************/

char *add_file_dep(struct a09 *a09,char const *filename)
{
  char   **deps;
  char    *name;
  size_t   len;
  
  assert(a09      != NULL);
  assert(filename != NULL);
  
  for (size_t i = 0 ; i < a09->ndeps ; i++)
  {
    if (strcmp(a09->deps[i],filename) == 0)
      return a09->deps[i];
  }
  
  len  = strlen(filename) + 1;
  name = malloc(len);
  if (name == NULL)
  {
    message(a09,MSG_ERROR,"E0046: out of memory");
    return NULL;
  }
  
  deps = realloc(a09->deps,(a09->ndeps + 1) * sizeof(char *));
  if (deps == NULL)
  {
    free(name);
    message(a09,MSG_ERROR,"E0046: out of memory");
    return NULL;
  }
  
  memcpy(name,filename,len);
  name[len - 1]           = '\0';
  a09->deps               = deps;
  a09->deps[a09->ndeps++] = name;
  
  return name;
}

/**************************************************************************/

static bool add_include_dir(struct a09 *a09,char const *filename)
{
  char   **includes;
  char    *name;
  size_t   len;
  
  assert(a09      != NULL);
  assert(filename != NULL);
  
  len  = strlen(filename) + 1;
  name = malloc(len);
  if (name == NULL)
  {
    perror(filename);
    return false;
  }
  
  includes = realloc(a09->includes,(a09->nincs + 1) * sizeof(char *));
  if (includes == NULL)
  {
    free(name);
    perror(filename);
    return false;
  }
  
  memcpy(name,filename,len);
  name[len - 1]               = '\0';
  a09->includes               = includes;
  a09->includes[a09->nincs++] = name;
  message(a09,MSG_DEBUG,"include '%s'",name);
  return true;
}

/**************************************************************************/

static bool default_include_dirs(struct a09 *a09)
{
  assert(a09 != NULL);
  
  char const *inc = getenv("A09_INCLUDE_PATH");
  char       *cinc;
  char       *copy;
  size_t      len;
  
  if (inc == NULL) return true;
  
  len  = strlen(inc);
  copy = malloc(len + 1);
  if (copy == NULL)
    return message(a09,MSG_ERROR,"E0046: out of memory");
  memcpy(copy,inc,len);
  copy[len] = '\0';
  cinc      = copy;
  
  do
  {
    char *path = strchr(copy,PATH_SEPARATOR);
    if (path != NULL)
      *path++ = '\0';
    if (!add_include_dir(a09,copy))
    {
      free(cinc);
      return false;
    }
    copy = path;
  } while (copy != NULL);
  
  free(cinc);
  return true;
}

/**************************************************************************/

static bool add_define(struct a09 *a09,char const *def)
{
  label          define;
  unsigned long  val;
  struct symbol *sym;
  char const    *eq = strchr(def,'=');
  
  if (eq == NULL)
  {
    size_t len = strlen(def);
    if (len > sizeof(define.text))
    {
      fprintf(stderr,"define name '%s' too long\n",def);
      return false;
    }
    define.len = len;
    memcpy(define.text,def,define.len);
    val = 1;
  }
  else
  {
    char *end;
    char const *tval = eq + 1;
    bool  not        = false;
    bool  neg        = false;
    
    if ((size_t)(eq - def) > sizeof(define.text))
    {
      fprintf(stderr,"define name '%s' too long\n",def);
      return false;
    }
    
    define.len = (unsigned char)(eq - def);
    memcpy(define.text,def,define.len);
    eq++;
    
    if (eq[0] == '\0')
    {
      fprintf(stderr,OPT "D missing value\n");
      return false;
    }
    else if (eq[0] == '-')
    {
      neg = true;
      eq++;
    }
    else if (eq[0] == '~')
    {
      not = true;
      eq++;
    }
    
    errno = 0;
    val   = strtoul(eq,&end,0);
    if (errno != 0)
    {
      fprintf(stderr,"value '%s' unparsable\n",tval);
      return false;
    }
    if (val > 65535uL)
    {
      fprintf(stderr,"value '%s' exceeds 16 bits\n",tval);
      return false;
    }
    
    if (neg)
      val = -val;
    else if (not)
      val = ~val;
  }
  
  if (define.len == 1)
    if ((toupper(define.text[0]) == 'A') || (toupper(define.text[0]) == 'B') || (toupper(define.text[0]) == 'D'))
      fprintf(stderr,"define '%*s' could be mistaken for register in index",define.len,define.text);
      
  sym = symbol_find(a09,&define);
  if (sym != NULL)
  {
    fprintf(stderr,"define '%.*s' is already defined\n",define.len,define.text);
    return false;
  }
  
  sym = symbol_add(a09,&define,val);
  if (sym == NULL)
  {
    fprintf(stderr,"could not allocate memory\n");
    return false;
  }
  
  sym->type = SYM_EQU;
  return true;
}

/**************************************************************************/

bool read_line(struct a09 *a09,FILE *in,struct buffer *buffer)
{
  assert(in     != NULL);
  assert(buffer != NULL);
  
  buffer->widx = 0;
  buffer->ridx = 0;
  
  while(!feof(in))
  {
    int c = fgetc(in);
    if (c == EOF)
    {
      if (buffer->widx == 0)
        break;
      else
        return message(a09,MSG_ERROR,"E0010: unexpected end of input");
    }
    else if (c == '\n')
      break;
    else if ((c == '\t') || ((c >= ' ') && (c <= '~')))
    {
      if (buffer->widx == sizeof(buffer->buf)-1)
        return message(a09,MSG_ERROR,"E0109: input line too long");
      buffer->buf[buffer->widx++] = c;
    }
    else
      return message(a09,MSG_ERROR,"E0110: invalid character '%c' (%d) on input",(unsigned char)c,(unsigned char)c);
  }
  
  assert(buffer->widx < sizeof(buffer->buf));
  buffer->buf[buffer->widx] = '\0';
  return true;
}

/**************************************************************************/

bool read_label(struct buffer *buffer,label *label,char c)
{
  bool toolong = false;
  
  assert(buffer != NULL);
  assert(label  != NULL);
  assert(isgraph(c));
  
  size_t i = 0;
  
  while(isLabel(c))
  {
    if (i < sizeof(label->text))
      label->text[i++] = c;
    else
      toolong = true;
    c = buffer->buf[buffer->ridx++];
  }
  
  label->len = i;
  assert(buffer->ridx > 0);
  buffer->ridx--;
  return toolong;
}

/**************************************************************************/

bool parse_label(label *res,struct buffer *buffer,struct a09 *a09,int pass)
{
  assert(res    != NULL);
  assert(buffer != NULL);
  assert(a09    != NULL);
  assert((pass == 1) || (pass == 2));
  
  label tmp;
  char  c = buffer->buf[buffer->ridx];
  bool  toolong;
  
  if (isID(c))
  {
    buffer->ridx++;
    toolong = read_label(buffer,&tmp,c);
    if (tmp.text[0] == '.')
    {
      memcpy(res->text,a09->label.text,a09->label.len);
      size_t len = min(tmp.len,sizeof(tmp.text) - a09->label.len);
      assert(len <= sizeof(res->text));
      memcpy(&res->text[a09->label.len],tmp.text,len);
      res->len = a09->label.len + len;
      assert(res->len <= sizeof(res->text));
      if ((pass == 1) && (a09->label.len + tmp.len > sizeof(res->text)))
        message(a09,MSG_WARNING,"W0001: label '%.*s' exceeds %zu characters",res->len,res->text,sizeof(res->text));
    }
    else
    {
      if (toolong && (pass == 1))
        message(a09,MSG_WARNING,"W0001: label '%.*s' exceeds %zu characters",tmp.len,tmp.text,sizeof(tmp.text));
      *res = tmp;
    }
    return true;
  }
  else
    return false;
}

/**************************************************************************/

void upper_label(label *res)
{
  assert(res != NULL);
  for (size_t i = 0 ; i < res->len ; i++)
    res->text[i] = toupper(res->text[i]);
}

/**************************************************************************/

char skip_space(struct buffer *buffer)
{
  assert(buffer != NULL);
  
  char c;
  
  do
  {
    c = buffer->buf[buffer->ridx];
    if (c == '\0')
      return c;
    buffer->ridx++;
  } while (isspace(c));
  
  return c;
}

/**************************************************************************/

bool print_list(struct a09 *a09,struct opcdata *opd,bool labelonly)
{
  assert(a09 != NULL);
  assert(opd != NULL);
  
  if (a09->list != NULL)
  {
    if ((opd->sz == 0) && (opd->datasz == 0))
    {
      if (labelonly && opd->label.len > 0)
        fprintf(a09->list,"%04X:                %*s",a09->pc,a09->list_pad,"");
      else
        fprintf(a09->list,"                     %*s",a09->list_pad,"");
    }
    else
    {
      if (opd->data)
      {
        size_t c = 0; /* # byte columns printed */
        fprintf(a09->list,"%04X: ",a09->pc);
        for (size_t i = 0 ; i < opd->sz ; i++,c++)
          fprintf(a09->list,"%02X",opd->bytes[i]);
        for ( ; c < sizeof(opd->bytes) ; c++)
          fprintf(a09->list,"  ");
        if (opd->truncate)
          fprintf(a09->list,"...");
        else
          fprintf(a09->list,"   ");
        fprintf(a09->list,"%*s",a09->list_pad,"");
      }
      else
      {
        size_t i = 0; /* index into opd->bytes[] */
        size_t c = 0; /* # byte columns printed  */
        
        fprintf(a09->list,"%04X: %02X",a09->pc,opd->bytes[i++]);
        c++;
        
        if ((opd->bytes[0] == 0x10) || (opd->bytes[0] == 0x11))
        {
          fprintf(a09->list,"%02X  ",opd->bytes[i++]);
          c++;
        }
        else
        {
          fprintf(a09->list,"    ");
          c++;
        }
        
        for ( ; i < opd->sz  ; i++)
        {
          fprintf(a09->list,"%02X",opd->bytes[i]);
          c++;
        }
        
        for ( ; c < 5 ; c++)
          fprintf(a09->list,"  ");
          
        if (a09->cc)
        {
          if ((opd->op != NULL) && (opd->op->flag[0] != '\0'))
            fprintf(a09->list," {%s}",opd->op->flag);
          else
            fputs("        ",a09->list);
        }
        
        if (a09->cycles && !opd->data)
        {
          char tcyc[42];
          
          if (a09->cycles_detailed && (opd->ecycles > 0))
            snprintf(tcyc,sizeof(tcyc),"[%zu+%zu]",opd->cycles,opd->ecycles);
          else if (opd->acycles > 0)
            snprintf(tcyc,sizeof(tcyc),"[%zu/%zu]",opd->cycles,opd->acycles);
          else
            snprintf(tcyc,sizeof(tcyc),"[%zu]",opd->cycles + opd->ecycles);
            
          fprintf(a09->list," %-8s",tcyc);
          
          if (a09->cycles_total)
          {
            a09->total_cycles += opd->cycles + opd->ecycles;
            fprintf(a09->list," %7zu",a09->total_cycles);
          }
        }
        fprintf(a09->list,"   ");
      }
    }
    
    fprintf(a09->list," %5zu | ",a09->lnum);
    for (size_t i = 0 , w = 0 ; i < a09->inbuf.widx ; i++)
    {
      if (a09->inbuf.buf[i] == '\t')
      {
        for (size_t num = 8 - (w & 7) , j = 0 ; j < num ; j++)
        {
          fputc(' ',a09->list);
          w++;
        }
      }
      else
      {
        fputc(a09->inbuf.buf[i],a09->list);
        w++;
      }
    }
    fputc('\n',a09->list);
  }
  
  return true;
}

/**************************************************************************/

static bool parse_line(struct a09 *a09,struct buffer *buffer,int pass)
{
  assert(a09    != NULL);
  assert(buffer != NULL);
  assert((pass == 1) || (pass == 2));
  
  char           c;
  bool           rc;
  struct opcdata opd =
  {
    .a09      = a09,
    .op       = NULL,
    .buffer   = buffer,
    .label    = { .len = 0 },
    .pass     = pass,
    .sz       = 0,
    .data     = false,
    .truncate = false,
    .datasz   = 0,
    .cycles   = 0,
    .ecycles  = 0,
    .acycles  = 0,
    .mode     = AM_INHERENT,
    .value    =
    {
      .value        = 0,
      .bits         = 0,
      .unknownpass1 = false,
      .defined      = false,
      .external     = false,
    },
    .bits     = 16,
    .pcrel    = false,
  };
  
  if (parse_label(&opd.label,&a09->inbuf,a09,pass))
  {
    if (pass == 1)
    {
      if (symbol_add(a09,&opd.label,a09->pc) == NULL)
        return false;
    }
    else if (pass == 2)
    {
      /*--------------------------------------------------------------
      ; On pass 2, all ADDRESS labels should be the same.  If they're not,
      ; there's an internal error somewhere, so abort the assembly to avoid
      ; troubleshooting an assembler error in the program we're writing.
      ;---------------------------------------------------------------*/
      struct symbol *sym = symbol_find(a09,&opd.label);
      if (sym == NULL)
        return message(a09,MSG_ERROR,"E0001: Internal error---'%.*s' should exist, but doesn't",a09->label.len,a09->label.text);
      if ((sym->type == SYM_ADDRESS) && (sym->value != (uint16_t)(a09->pc + a09->phase)))
        return message(a09,MSG_ERROR,"E0002: Internal error---out of phase;\n\t'%.*s' = %04X pass 1, %04X pass 2",a09->label.len,a09->label.text,sym->value,(uint16_t)(a09->pc + a09->phase));
      a09->lastsym = sym;
    }
    
    /*-------------------------------------------------------------------
    ; Check to see if we have a global label in case we have a local label
    ;--------------------------------------------------------------------*/
    
    if ((pass == 1) && (opd.label.text[0] == '.') && (a09->label.len == 0))
      message(a09,MSG_WARNING,"W0010: missing initial label");
      
    /*-----------------------------------
    ; store the current global label
    ;------------------------------------*/
    
    a09->label = opd.label;
    char *p    = memchr(a09->label.text,'.',a09->label.len);
    if (p != NULL)
      a09->label.len = (unsigned char)(p - a09->label.text);
  }
  
  c = skip_space(&a09->inbuf);
  
  if (isEOL(c))
    return print_list(a09,&opd,true);
    
  a09->inbuf.ridx--; /*  ungetc() */
  
  if (!parse_op(&a09->inbuf,&opd.op))
    return message(a09,MSG_ERROR,"E0003: unknown opcode");
    
  opd.cycles  = opd.op->cycles;
  rc          = opd.op->func(&opd);
  
  if (pass == 2)
  {
    if (!labeled(&opd) && (opd.op->cycles > 0))
    {
      if (
              (a09->prevop == 0x16) /* LBRA         */
           || (a09->prevop == 0x20) /* BRA          */
           || (a09->prevop == 0x0E) /* JMP direct   */
           || (a09->prevop == 0x6E) /* JMP indexed  */
           || (a09->prevop == 0x7E) /* JMP extended */
         )
      {
        if (a09->prevop != opd.op->opcode) /* skip jump table */
          message(a09,MSG_WARNING,"W0022: possible dead code");
      }
      else if ((a09->prevop == 0x39) || (a09->prevop == 0x3B)) /* RTS RTI */
      {
        message(a09,MSG_WARNING,"W0022: possible dead code");
      }
      else if ((a09->prevop == 0x35) || (a09->prevop == 0x37)) /* PULS PULU */
      {
        if ((a09->prevpb & 0x80) == 0x80) /* pull PC */
          message(a09,MSG_WARNING,"W0022: possible dead code");
      }
      else if (a09->prevop == 0x1F) /* TFR */
      {
        if ((a09->prevpb & 0x0F) == 0x05) /* transfer to PC */
          message(a09,MSG_WARNING,"W0022: possible dead code");
      }
      else if (a09->prevop == 0x1E) /* EXG */
      {
        if (((a09->prevpb & 0xF0) == 0x50) || ((a09->prevpb & 0x0F) == 0x05))
          message(a09,MSG_WARNING,"W0022: possible dead code");
      }
    }
  }
  
  a09->prevop = opd.op->opcode;
  a09->prevpb = opd.bytes[1];
  
  if (rc)
  {
    print_list(a09,&opd,false);
    
    if (opd.data)
      a09->pc += opd.datasz;
    else
      a09->pc += opd.sz;
      
    if ((pass == 2) && (opd.sz > 0) && (opd.datasz == 0) && a09->obj)
      return a09->format.write(&a09->format,&opd,opd.bytes,opd.sz,INSTRUCTION);
  }
  
  return rc;
}

/**************************************************************************/

bool assemble_pass(struct a09 *a09,int pass)
{
  assert(a09     != NULL);
  assert(a09->in != NULL);
  assert(pass    >= 1);
  assert(pass    <= 2);
  
  label saved = a09->label;
  a09->lnum   = 0;
  
  rewind(a09->in);
  message(a09,MSG_DEBUG,"Pass %d",pass);
  
  if (a09->runtests)
    if (!test_pass_start(a09,pass))
      return false;
      
  if (!a09->format.pass_start(&a09->format,a09,pass))
    return false;
    
  if ((pass == 2) && (a09->listfile != NULL))
  {
    fprintf(
      a09->list,
      "                            %*s| FILE %s\n",
      a09->list_pad,"",
      a09->infile
    );
  }
  
  while(!feof(a09->in))
  {
    if (!read_line(a09,a09->in,&a09->inbuf))
      return false;
    a09->lnum++;
    if (!parse_line(a09,&a09->inbuf,pass))
      return false;
  }
  
  if ((pass == 2) && (a09->listfile != NULL))
  {
    fprintf(
      a09->list,
      "                            %*s| END-OF-LINE\n",
      a09->list_pad,""
    );
  }
  
  if (!a09->format.pass_end(&a09->format,a09,pass))
    return false;
    
  if (a09->runtests)
    if (!test_pass_end(a09,pass))
      return false;
      
  a09->label = saved;
  return true;
}

/**************************************************************************/

static bool nowarnlist(struct a09 *a09,char const *warnings)
{
  assert(a09 != NULL);
  
  if (warnings == NULL)
  {
    fprintf(stderr,OPT "n: missing list of warnings\n");
    return false;
  }
  
  while(true)
  {
    if (!disable_warning(a09,warnings))
    {
      fprintf(stderr,OPT "n: improper warning tag '%s'\n",warnings);
      return false;
    }
    warnings += 5;
    if (*warnings == '\0')
      break;
    if (*warnings++ != ',')
    {
      fprintf(stderr,OPT "n: missing expected comma\n");
      return false;
    }
  }
  
  return true;
}

/**************************************************************************/

static bool notest(struct a09 *a09,char const *list,char opt)
{
  assert(a09  != NULL);
  
  if (list == NULL)
  {
    fprintf(stderr,OPT "x: missing list of tests\n");
    return false;
  }
  
  for (char const *p = list ; ; )
  {
    unsigned long int  v;
    div_t              res;
    
    errno = 0;
    v     = strtoul(p,(char **)&p,0);
    if ((errno != 0) || (v > (sizeof(a09->notest) * (size_t)CHAR_BIT) - 1))
    {
      fprintf(stderr,OPT "%c: invalid test number\n",opt);
      return false;
    }
    res = div((int)v - 1,CHAR_BIT);
    a09->notest[res.quot] ^= 1 << res.rem;
    
    if (*p == '\0')
      break;
    else if (*p == ',')
    {
      p++;
      continue;
    }
    else if (*p == '-')
    {
      unsigned long int v2;
      
      p++;
      errno = 0;
      v2    = strtoul(p,(char **)&p,0);
      if ((errno != 0) || (v2 > 1023uL))
      {
        fprintf(stderr,OPT "%c: invalid test number\n",opt);
        return false;
      }
      
      if (v2 <= v)
      {
        fprintf(stderr,OPT "%c: not a valid range\n",opt);
        return false;
      }
      
      for ( v = v + 1 ; v <= v2 ; v++)
      {
        res = div((int)v - 1,CHAR_BIT);
        a09->notest[res.quot] ^= 1 << res.rem;
      }
      
      if (*p == '\0')
        break;
      else if (*p == ',')
      {
        p++;
        continue;
      }
      else
      {
        fprintf(stderr,OPT "%c: invalid test number\n",opt);
        return false;
      }
    }
    else
    {
      fprintf(stderr,OPT "%c: invalid specification '%s'\n",opt,list);
      return false;
    }
  }
  return true;
}

/**************************************************************************/

static int usage(char const *prog)
{
  fprintf(
           stdout,
           "usage: %s [options] [file]\n"
           OC "D define\tdefine value\n"
           OC "I dir\t\tadd directory for include files\n"
           OC "M\t\tgenerate Makefile dependencies to stdout\n"
           OC "T\t\trun tests with TAP output to stdout\n"
           OC "c file\t\tcore file (of 6809 VM) name (only if running tests)\n"
           OC "d\t\tdebug output\n"
           OC "e ('a'|'c'|'d'|'f'|'t')\n"
           "\t\ta\texplicit addressing mode required\n"
           "\t\tc\tadd cycles to listing file\n"
           "\t\td\tadd detailed cycles\n"
           "\t\tf\tadd flags to listing file\n"
           "\t\tt\ttotal cycles\n"
           OC "f format\toutput format (default bin)\n"
           OC "h\t\thelp (this text)\n"
           OC "l file\t\tlist filename\n"
           OC "n Wxxxx\tsupress the given warnings\n"
           OC "o file\t\toutput filename\n"
           OC "r\t\trandomize the testing order (only if running tests)\n"
           OC "s seed\t\tseed randomizer for testing order\n"
           OC "t\t\trun tests\n"
           OC "w\t\tfail assembler if warnings\n"
           OC "x numlist\tskip running given tests\n"
           OC "y numlist\tonly run given tests\n"
           "\n"
           "\tIf no input file given, code read from stdin\n"
           "\tIf no output file given, code written to stdout\n"
           "\tOptions " OPT "x and " OPT "y are mutually exclusive---use separately\n"
           "\n"
           "\tformat: bin rsdos srec basic dragon\n"
           "\tnumlist: N1,N2,N3-N4\n"
           "\tdefine: name[=number]\n"
           "%s"
           "%s"
           "%s"
           "%s"
           "%s"
           "",
           prog,
           format_bin_usage,
           format_rsdos_usage,
           format_srec_usage,
           format_basic_usage,
           format_dragon_usage
         );
  return -1;
}

/**************************************************************************/

static int parse_command(int argc,char *argv[],struct a09 *a09)
{
  struct arg arg;
  char       c;
  
  assert(argc >= 1);
  assert(argv != NULL);
  assert(a09  != NULL);
  
  arg_init(&arg,argv,argc);
  
  while((c = arg_next(&arg)) != '\0')
  {
    char const *file;
    char const *format;
    char const *extra;
    char const *def;
    
    switch(c)
    {
      case 'D':
           if ((def = arg_arg(&arg)) == NULL)
           {
             fprintf(stderr,OPT "D: missing define\n");
             return -1;
           }
           if (!add_define(a09,def))
             return -1;
           break;
           
      case 'I':
           if ((file = arg_arg(&arg)) == NULL)
           {
             fprintf(stderr,OPT "I: missing paths\n");
             return -1;
           }
           if (!add_include_dir(a09,file))
             return -1;
           break;
           
      case 'M':
           a09->mkdeps = true;
           break;
           
      case 'T':
           a09->runtests = true;
           a09->tapout   = true;
           break;
           
      case 'c':
           if ((a09->corefile = arg_arg(&arg)) == NULL)
           {
             fprintf(stderr,OPT "c: missing file name\n");
             return -1;
           }
           break;
           
      case 'd':
           a09->debug = true;
           break;
           
      case 'e':
           if ((extra = arg_arg(&arg)) == NULL)
           {
             fprintf(stderr,OPT "e: missing argument\n");
             return -1;
           }
           
           while(*extra != '\0')
           {
             if (*extra == 'a')
               a09->exaddr = true;
             else if (*extra == 'c')
             {
               if (!a09->cycles_detailed)
                 a09->list_pad += 9;
               a09->cycles      = true;
             }
             else if (*extra == 'd')
             {
               if (!a09->cycles)
                 a09->list_pad      += 9;
               a09->cycles           = true;
               a09->cycles_detailed  = true;
             }
             else if (*extra == 'f')
             {
               a09->cc        = true;
               a09->list_pad += 8;
             }
             else if (*extra == 't')
               a09->cycles_total = true;
             else
             {
               fprintf(stderr,OPT "e: unsupported option '%c'\n",*extra);
               return -1;
             }
             extra++;
           }
           
           if (a09->cycles && a09->cycles_total)
             a09->list_pad += 8;
             
           break;
           
      case 'f':
           format = arg_arg(&arg);
           
           if (format == NULL)
           {
             fprintf(stderr,OPT "f: missing format\n");
             return -1;
           }
           else if (strcmp(format,"bin") == 0)
           {
             if (!format_bin_init(a09))
               return -1;
           }
           else if (strcmp(format,"rsdos") == 0)
           {
             if (!format_rsdos_init(a09))
               return -1;
           }
           else if (strcmp(format,"srec") == 0)
           {
             if (!format_srec_init(a09))
               return -1;
           }
           else if (strcmp(format,"basic") == 0)
           {
             if (!format_basic_init(a09))
               return -1;
           }
           else if (strcmp(format,"dragon") == 0)
           {
             if (!format_dragon_init(a09))
               return -1;
           }
           else
           {
             fprintf(stderr,OPT "f: '%s' not supported\n",format);
             return -1;
           }
           break;
           
      case 'h':
           return usage(argv[0]);
           
      case 'l':
           if ((a09->listfile = arg_arg(&arg)) == NULL)
           {
             fprintf(stderr,OPT "l: missing file name\n");
             return -1;
           }
           break;
           
      case 'n':
          if (!nowarnlist(a09,arg_arg(&arg)))
            return -1;
           break;
           
      case 'o':
           if ((a09->outfile = arg_arg(&arg)) == NULL)
           {
             fprintf(stderr,OPT "o: missing output file name\n");
             return -1;
           }
           break;
           
      case 'r':
           a09->rndtests = true;
           break;
           
      case 's':
           if (!arg_unsigned_int(&a09->seed,&arg,0,UINT_MAX))
           {
             fprintf(stderr,OPT "s: value exceeds limit of %u\n",UINT_MAX);
             return -1;
           }
           break;
           
      case 't':
           a09->runtests = true;
           break;
           
      case 'w':
           a09->fail_warn = true;
           break;
           
      case 'x':
           if (!notest(a09,arg_arg(&arg),c))
             return -1;
           break;
           
     case 'y':
          memset(a09->notest,UCHAR_MAX,sizeof(a09->notest));
          if (!notest(a09,arg_arg(&arg),c))
            return -1;
          break;
          
      default:
           if (!a09->format.cmdline(&a09->format,a09,&arg,c))
           {
             fprintf(stderr,"unsupported option '%c'\n",c);
             return -1;
           }
           break;
    }
  }
  
  return arg_done(&arg);
}

/**************************************************************************/

static void warning_unused_symbols(struct a09 *a09,tree__s *tree)
{
  assert(a09 != NULL);
  
  if (tree != NULL)
  {
    warning_unused_symbols(a09,tree->left);
    struct symbol *sym = tree2sym(tree);
    if ((sym->refs == 0) && (sym->type == SYM_ADDRESS))
    {
      a09->lnum = sym->ldef;
      message(a09,MSG_WARNING,"W0002: symbol '%.*s' defined but not used",sym->name.len,sym->name.text);
    }
    warning_unused_symbols(a09,tree->right);
  }
}

/**************************************************************************/

static void dump_symbols(FILE *out,tree__s *tree)
{
  assert(out != NULL);
  
  if (tree != NULL)
  {
    static char const *const symtypes[] =
    {
      [SYM_UNDEF]   = "undefined",
      [SYM_ADDRESS] = "address",
      [SYM_EQU]     = "equate",
      [SYM_SET]     = "set",
      [SYM_PUBLIC]  = "public",
      [SYM_EXTERN]  = "extern",
    };
    
    dump_symbols(out,tree->left);
    struct symbol *sym = tree2sym(tree);
    if ((sym->type != SYM_SET) && (sym->refs > 0))
    {
      fprintf(
             out,
             "%5zu | %-11.11s %04X %5zu %.*s\n",
             sym->ldef,
             symtypes[sym->type],
             sym->value,
             sym->refs,
             sym->name.len,sym->name.text
          );
    }
    dump_symbols(out,tree->right);
  }
}

/**************************************************************************/

static bool copyfile(FILE *out,FILE *in)
{
  assert(out != NULL);
  assert(in  != NULL);
  
  while (!feof(in))
  {
    char   buffer[BUFSIZ];
    size_t bytes = fread(buffer,1,sizeof(buffer),in);
    if (ferror(in))
      return false;
    fwrite(buffer,1,bytes,out);
    if (ferror(out))
      return false;
  }
  return true;
}

/**************************************************************************/

static int cleanup(struct a09 *a09,bool success)
{
  assert(a09 != NULL);
  
  if (a09->runtests && (a09->tests != NULL)) test_fini(a09);
  if (a09->out != NULL)                      fclose(a09->out);
  if (a09->in  != NULL)                      fclose(a09->in);
  
  if (a09->fail_warn && a09->warning)
  {
    success    = false;
    a09->error = true;
  }
  
  if (!success)
  {
    if (a09->listfile && a09->error)
      remove(a09->listfile);
    if ((a09->outfile != NULL) && (a09->outfile[0] != '\0'))
      remove(a09->outfile);
  }
  
  a09->format.fini(&a09->format,a09);
  
  symbol_freetable(a09->symtab);
  for (size_t i = 0 ; i < a09->ndeps ; i++)
    free(a09->deps[i]);
  free(a09->deps);
  for (size_t i = 0 ; i < a09->nincs ; i++)
    free(a09->includes[i]);
  free(a09->includes);
  return success ? 0 : 1;
}

/**************************************************************************/

int main(int argc,char *argv[])
{
  int        fi;
  bool       rc;
  struct a09 a09 =
  {
    .infile          = NULL,
    .outfile         = NULL,
    .listfile        = NULL,
    .corefile        = NULL,
    .deps            = NULL,
    .includes        = NULL,
    .ndeps           = 0,
    .nincs           = 0,
    .in              = NULL,
    .out             = NULL,
    .list            = NULL,
    .tests           = NULL,
    .inbuf           = { .buf = { '\0' }, .widx = 0, .ridx = 0 },
    .lnum            = 0,
    .total_cycles    = 0,
    .symtab          = NULL,
    .lastsym         = NULL,
    .nowarn          = {0},
    .label           = { .len = 0, .text = { '\0' } },
    .seed            = 0,
    .list_pad        = 0,
    .pc              = 0,
    .phase           = 0,
    .dp              = 0,
    .prevop          = 0x01, /* not a valid opcode */
    .prevpb          = 0,    /* filled by PULx, TFR, EXT */
    .error           = false,
    .debug           = false,
    .mkdeps          = false,
    .obj             = true,
    .runtests        = false,
    .rndtests        = false,
    .tapout          = false,
    .cc              = false,
    .cycles          = false,
    .cycles_detailed = false,
    .cycles_total    = false,
    .fail_warn       = false,
    .warning         = false,
    .exaddr          = false,
    .notest          = {0},
  };
  
  symbol_add(&a09,&(label){ .text = "__A09__"      , .len =  7 },1)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__6809__"     , .len =  8 },1)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__BIN__"      , .len =  7 },0)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__RSDOS__"    , .len =  9 },0)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__SREC__"     , .len =  8 },0)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__BASIC__"    , .len =  9 },0)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__DRAGON__"   , .len = 10 },0)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__IEEE_754__" , .len = 12 },0)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__MSFP__"     , .len =  8 },0)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__LBFP__"     , .len =  8 },0)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__TEST__"     , .len =  8 },0)->type = SYM_EQU;
  symbol_add(&a09,&(label){ .text = "__INCLUDED__" , .len = 12 },0)->type = SYM_EQU;
  
  format_bin_init(&a09);
  
  if (!default_include_dirs(&a09))
    return cleanup(&a09,false);
    
  if ((fi = parse_command(argc,argv,&a09)) == -1)
    return cleanup(&a09,false);
    
  if (a09.runtests)
    if (!test_init(&a09))
      return cleanup(&a09,false);
      
  if (fi == argc)
  {
    a09.infile = "";
    a09.in     = tmpfile();
    
    if (a09.in == NULL)
    {
      message(&a09,MSG_ERROR,"E0083: can't process input");
      return cleanup(&a09,false);
    }
    
    if (!copyfile(a09.in,stdin))
    {
      message(&a09,MSG_ERROR,"E0083: can't process input");
      return cleanup(&a09,false);
    }
  }
  else
  {
    a09.infile = add_file_dep(&a09,argv[fi]);
    a09.in     = fopen(a09.infile,"r");
    if (a09.in == NULL)
    {
      perror(a09.infile);
      return cleanup(&a09,false);
    }
  }
  
  if (!assemble_pass(&a09,1))
    return cleanup(&a09,false);
    
  if (a09.mkdeps)
  {
    int len = printf("%s:",a09.outfile ? a09.outfile : "");
    
    for (size_t i = 0 ; i < a09.ndeps ; i++)
    {
      size_t fnlen = strlen(a09.deps[i]);
      if (fnlen + (unsigned)len > 77u)
      {
        printf(" \\\n ");
        len = 1;
      }
      len += printf(" %s",a09.deps[i]);
    }
    
    putchar('\n');
    return cleanup(&a09,true);
  }
  
  if (a09.outfile == NULL)
  {
    a09.outfile = "";
    a09.out     = tmpfile();
  }
  else
    a09.out = fopen(a09.outfile,"wb");
    
  if (a09.out == NULL)
  {
    perror(a09.outfile ? a09.outfile : "");
    return cleanup(&a09,false);
  }
  
  if (a09.listfile != NULL)
  {
    a09.list = fopen(a09.listfile,"w");
    if (a09.list == NULL)
    {
      perror(a09.listfile);
      return cleanup(&a09,false);
    }
  }
  
  /*-----------------------------------------------------------------------
  ; This initialization phase belongs here and not in assemble_pass().  We
  ; don't want to reset the PC or DP or global label when using INCLUDE.
  ;------------------------------------------------------------------------*/
  
  a09.pc      = 0;
  a09.dp      = 0;
  a09.prevop  = 0x01;
  a09.lastsym = NULL;
  a09.label   = (label){ .len = 0 , .text = { '\0' } };
  rc          = assemble_pass(&a09,2);
  
  message(&a09,MSG_DEBUG,"Post assembly phases");
  
  if (rc)
    if (a09.runtests && !a09.error)
      rc = test_run(&a09);
      
  if (rc)
    warning_unused_symbols(&a09,a09.symtab);
    
  if (a09.list != NULL)
  {
    fprintf(a09.list,"\n");
    dump_symbols(a09.list,a09.symtab);
    fclose(a09.list);
  }
  
  if (a09.outfile[0] == '\0')
  {
    rewind(a09.out);
    if (!copyfile(stdout,a09.out))
    {
      message(&a09,MSG_ERROR,"E0040: failed writing object file");
      return cleanup(&a09,false);
    }
  }
  
  return cleanup(&a09,rc);
}
