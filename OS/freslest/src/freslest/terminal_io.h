#pragma once
#include <cstdint>
#include "terminal_fs.h"
#include <dirent.h>
#include <fcntl.h>
#include <utime.h>
#include <memory>
#include <new>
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
    auto build=[&](int i,const char *path,char *out){
        int n=snprintf(out,sizeof(a),"%s%s",io.root(i),path+strlen(alias(i)));
        return n>0 && size_t(n)<sizeof(a);
    };
    if(!build(v,r.from,a)||(dest>=0&&!build(dest,r.to,b)))return ENAMETOOLONG;
    if((r.op==Make||r.op==Touch||r.op==Delete||r.op==Move)&&!io.writable(v))return EROFS;
    if((r.op==Copy||r.op==Move)&&dest>=0&&!io.writable(dest))return EROFS;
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
    if(st.st_size<0)return EFBIG;
    char tmp[Path+64];
    int length=snprintf(tmp,sizeof(tmp),"%.*s/.fmui-copy-%08x",int(strrchr(b,'/')-b),b,io.nonce());
    if(length<0||size_t(length)>=sizeof(tmp)||strlen(tmp+strlen(io.root(dest)))>255)return ENAMETOOLONG;
    if(uint64_t(st.st_size)>io.freeBytes(dest))return ENOSPC;
    // One allocation per operation. Keep the two data blocks off the task stack.
    constexpr size_t block=8192;
    std::unique_ptr<char[]> data(new(std::nothrow) char[block*2]);
    if(!data)return ENOMEM;
    int in=open(a,O_RDONLY);if(in<0)return errno;
    int out=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(out<0){error=errno;close(in);return error;}
    // Pass 1 copies. Pass 2 compares actual bytes read back after fsync and
    // close. This also handles same-volume copies using only two open files.
    for(unsigned pass=0;pass<2 && !error;++pass){
        if(pass){
            if(lseek(in,0,SEEK_SET)!=0){error=EIO;break;}
            out=open(tmp,O_RDONLY);
            if(out<0){error=errno;break;}
        }
        off_t total=0;
        while(!(error=check())){
            ssize_t n=read(in,data.get(),block);
            if(n<=0){if(n<0)error=errno?errno:EIO;break;}
            if(n>st.st_size-total){error=EBUSY;break;}
            for(ssize_t k=0;k<n;){
                ssize_t done=pass?read(out,data.get()+block+k,n-k):write(out,data.get()+k,n-k);
                if(done<=0){error=done<0&&errno?errno:EIO;break;}
                k+=done;
            }
            if(error)break;
            if(pass && memcmp(data.get(),data.get()+block,n)){error=EIO;break;}
            total+=n;
        }
        if(!error&&total!=st.st_size)error=EIO;
        if(!error&&!pass&&fsync(out))error=errno?errno:EIO;
        if(!error&&pass&&read(out,data.get(),1)!=0)error=EIO;
        if(close(out)&&!error)error=errno?errno:EIO;
    }
    if(close(in)&&!error)error=errno?errno:EIO;
    if(!error)error=check();
    struct stat current{};
    if(!error&&(stat(a,&current)||!same(st,current)))error=EBUSY;
    if(!error&&(!unused()||rename(tmp,b)))error=errno?errno:EIO;
    if(error){if(io.valid(dest))unlink(tmp);return error;}
    if(r.op==Move){
        if((error=check()))return error;
        if(stat(b,&current)||!S_ISREG(current.st_mode)||current.st_size!=st.st_size)return EIO;
        if(!erase(a,st))return errno;
    }
    return 0;
}
}
