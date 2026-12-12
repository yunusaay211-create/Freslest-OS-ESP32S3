#pragma once
#include <cstdint>
#include "terminal_fs.h"
#include <dirent.h>
#include <fcntl.h>
#include <utime.h>
namespace termfs {
enum Operation{List,Change,Read,Make,Touch,Copy,Move,Delete};
struct Request{
    Operation op;char from[Path],to[Path];uint64_t media[3];struct stat expected;bool approved;
};
// Hooks hold SD/USB leases for the entire operation; polls revalidate the same
// physical media and yield to the watchdog. Native tests use temporary mounts.
template<class IO>int execute(Request &r,IO &io){
    int v=volume(r.from),dest=*r.to?volume(r.to):-1;
    if(!io.acquire(v)||!io.acquire(dest))return ENODEV;
    auto check=[&](){return io.poll(v,dest);};
    int error=check();if(error)return error;
    if(v<0){
        if(r.op==Change)return 0;
        if(r.op!=List)return EACCES;
        for(int i=0;i<3;++i)if(io.mounted(i))io.emit(alias(i));
        return 0;
    }
    char a[Path+32],b[Path+32];
    snprintf(a,sizeof(a),"%s%s",io.root(v),r.from+strlen(alias(v)));
    if(dest>=0)snprintf(b,sizeof(b),"%s%s",io.root(dest),r.to+strlen(alias(dest)));
    if((r.op==Make||r.op==Touch||r.op==Delete||r.op==Move)&&!writable(r.from))return EACCES;
    if((r.op==Copy||r.op==Move)&&(dest<0||!writable(r.to)))return EACCES;
    if(r.op==Make)return mkdir(a,0700)?errno:0;
    if(r.op==Touch){
        int fd=open(a,O_CREAT|O_EXCL|O_WRONLY,0600);
        if(fd<0){if(errno!=EEXIST)return errno;struct stat s{};if(stat(a,&s)||!S_ISREG(s.st_mode))return EINVAL;return utime(a,nullptr)?errno:0;}
        return close(fd)?errno:0;
    }
    struct stat st{};if(stat(a,&st))return errno;
    if(r.op==Change)return S_ISDIR(st.st_mode)?0:ENOTDIR;
    if(r.op==List){
        if(!S_ISDIR(st.st_mode)){io.emit(r.from);return 0;}
        DIR *d=opendir(a);if(!d)return errno;
        while(!(error=check())){errno=0;dirent *e=readdir(d);if(!e){error=errno;break;}if(e->d_name[0]!='.')io.emit(e->d_name);}
        closedir(d);return error;
    }
    if(r.op==Delete){if(!r.approved){r.expected=st;return 0;}return erase(a,r.expected)?0:errno;}
    if(r.op==Read){
        if(!S_ISREG(st.st_mode))return EISDIR;
        FILE *f=fopen(a,"rb");if(!f)return errno;char line[76];unsigned n=0;
        for(unsigned k=0;;++k){
            if(!(k%512)&&(error=check()))break;
            int c=fgetc(f);if(c==EOF){if(ferror(f))error=EIO;if(n){line[n]=0;io.emit(line);}break;}
            if(c=='\r')continue;
            if(c=='\n'){line[n]=0;io.emit(line);n=0;continue;}
            if(c=='\t')c=' ';
            if(c<32||c==127){error=EILSEQ;break;}
            line[n++]=char(c);if(n==sizeof(line)-1){line[n]=0;io.emit(line);n=0;}
        }
        fclose(f);return error;
    }
    auto unused=[&](){struct stat dst{};if(!stat(b,&dst)){errno=EEXIST;return false;}return errno==ENOENT;};
    if(!unused())return errno;
    if(r.op==Move&&v==dest)return rename(a,b)?errno:0;
    if(!S_ISREG(st.st_mode))return EISDIR;
    int in=open(a,O_RDONLY);if(in<0)return errno;
    char tmp[Path+64];snprintf(tmp,sizeof(tmp),"%.*s/.fmui-copy-%08x",int(strrchr(b,'/')-b),b,io.nonce());
    int out=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(out<0){error=errno;close(in);return error;}
    char data[1024];off_t total=0;
    while(!(error=check())){
        ssize_t n=read(in,data,sizeof(data));if(n<=0){if(n<0)error=errno;break;}
        for(ssize_t k=0;k<n;){ssize_t done=write(out,data+k,n-k);if(done<=0){error=errno?errno:EIO;break;}k+=done;}
        if(error)break;
        total+=n;
    }
    if(!error&&total!=st.st_size)error=EIO;
    if(!error&&fsync(out))error=errno;
    if(close(out)&&!error)error=errno;
    if(close(in)&&!error)error=errno;
    if(!error)error=check();
    struct stat current{};
    if(!error&&(stat(a,&current)||!same(st,current)))error=EBUSY;
    if(!error&&(!unused()||rename(tmp,b)))error=errno;
    if(error){if(io.valid(dest))unlink(tmp);return error;}
    if(r.op==Move){if((error=check()))return error;if(!erase(a,st))return errno;}
    return 0;
}
}
