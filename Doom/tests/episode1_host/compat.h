#include <ctype.h>
static inline char* strlwr(char* s) {
 for(char* p=s;*p;++p)*p=tolower((unsigned char)*p);
 return s;
}
