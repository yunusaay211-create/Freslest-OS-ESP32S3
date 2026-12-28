#pragma once
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
namespace termfs {
constexpr int Path=272,Command=224;
struct Args { int count=0; char *v[3]{}; };
inline bool parse(char *line,Args &a){
    a={};char *p=line,*w=line;
    while(*p){
        while(*p==' '||*p=='\t')++p;
        if(!*p)break;
        if(a.count==3)return false;
        a.v[a.count++]=w;char q=0;
        while(*p){char c=*p++;if(q){if(c==q)q=0;else *w++=c;}
            else if(c=='"'||c=='\'')q=c;
            else if(c==' '||c=='\t')break;
            else *w++=c;
        }
        if(q||w==a.v[a.count-1])return false;
        *w++=0;
    }
    return true;
}
inline const char *alias(int v){static const char *names[]={"/internal","/sd","/usb"};return names[v];}
inline int volume(const char *p){for(int i=0;i<3;++i){size_t n=strlen(alias(i));if(!strncmp(p,alias(i),n)&&(!p[n]||p[n]=='/'))return i;}return -1;}
inline bool resolve(const char *cwd,const char *arg,char (&out)[Path]){
    if(!arg||!*arg)return false;
    int n=*arg=='/'?snprintf(out,Path,"%s",arg):snprintf(out,Path,"%s%s%s",cwd,strcmp(cwd,"/")?"/":"",arg);
    if(n<0||n>=Path)return false;
    while(n>1&&out[n-1]=='/')out[--n]=0;
    if(!strcmp(out,"/"))return true;
    int v=volume(out);
    if(v<0 || strlen(out+strlen(alias(v)))>255)return false;
    for(char *p=out+1;*p;){char *end=strchr(p,'/');if(!end)end=p+strlen(p);
        if(p==end||*p=='.'||end[-1]=='.'||end[-1]==' '||end-p>255)return false;
        for(char *s=p;s!=end;++s)if((unsigned char)*s<32||strchr("\\:*?\"<>|~",*s))return false;
        p=*end?end+1:end;
    }return true;
}
inline bool writable(const char *p){
    int v=volume(p);if(v<0)return false;
    p+=strlen(alias(v));if(*p++!='/')return false;
    const char *const reserved[]={"frestore","fres3party","freslest","system","firmware","updates","update","doom","games","apps","note.txt","caine.dat","nvs","bootloader"};
    size_t n=strcspn(p,"/");
    for(auto r:reserved)if(n==strlen(r)&&!strncasecmp(p,r,n))return false;
    return strncasecmp(p,"freslest-",9)!=0;
}
inline bool same(const struct stat &a,const struct stat &b){return a.st_mode==b.st_mode && a.st_size==b.st_size && a.st_mtime==b.st_mtime && a.st_ino==b.st_ino;}
inline bool erase(const char *path,const struct stat &expected){
    struct stat s{};if(stat(path,&s))return false;
    if(!same(s,expected)){errno=EBUSY;return false;}
    if(S_ISDIR(s.st_mode))return !rmdir(path);
    if(!S_ISREG(s.st_mode)){errno=EINVAL;return false;}
    return !unlink(path);
}
}
