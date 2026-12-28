#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Bounded, non-recursive wildcard matching. No heap allocations or SDK calls.
// MS-FSA 2.1.4.4: *, ?, DOS_STAR (<), DOS_QM (>), DOS_DOT (").
static uint32_t smb_name_char(const char **p, const char *end)
{
  uint32_t c = (unsigned char)*(*p)++;
  unsigned extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
  if (!extra || end - *p < (ptrdiff_t)extra) return c;
  uint32_t value = c & (0x7f >> extra);
  for (unsigned i=0; i<extra; ++i) {
    unsigned b = (unsigned char)(*p)[i];
    if ((b & 0xc0) != 0x80) return c;
    value = (value << 6) | (b & 0x3f);
  }
  *p += extra;
  return value;
}

static uint32_t smb_name_fold(uint32_t c)
{
  if (c >= 'a' && c <= 'z') return c - 32;
  if (c >= 0x430 && c <= 0x44f) return c - 32;
  if (c == 0x451) return 0x401;
  return c;
}

static bool smb_name_matches(const char *pattern, const char *name, size_t bytes)
{
  if (bytes > 255) return false;
  if (!strcmp(pattern, "*") || !strcmp(pattern, "*.*")) return bytes != 0;
  uint32_t chars[255];
  unsigned count=0, last_dot=256;
  const char *p=name, *end=name+bytes;
  while (p<end) {
    chars[count]=smb_name_fold(smb_name_char(&p,end));
    if (chars[count]=='.') last_dot=count;
    ++count;
  }
  uint8_t prev[256]={1}, next[256];
  p=pattern; end=pattern+strlen(pattern);
  while (p<end) {
    uint32_t token=smb_name_fold(smb_name_char(&p,end));
    memset(next,0,sizeof(next));
    uint8_t star=0;
    for (unsigned j=0; j<=count; ++j) {
      if (token=='*' || token=='<') {
        star = prev[j] || star;
        next[j] |= star;
        if (token=='<' && j==last_dot) {
          // A DOS_STAR may consume the final dot, but must then advance
          // to the next expression token rather than consume its suffix.
          next[j+1] |= star;
          star=0;
        }
      } else if (token=='>') {
        // At a dot/end, all adjacent DOS_QMs can match zero characters.
        next[j]=(prev[j] && (j==count || chars[j]=='.')) ||
                (j && prev[j-1] && (chars[j-1]!='.' || j==count));
      } else if (token=='"') {
        next[j]=(j==count && prev[j]) || (j && prev[j-1] && chars[j-1]=='.');
      } else if (j) {
        next[j]=prev[j-1] && (token=='?' || token==chars[j-1]);
      }
    }
    memcpy(prev,next,sizeof(prev));
  }
  return prev[count] != 0;
}
