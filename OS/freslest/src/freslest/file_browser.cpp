#include "file_browser.h"
#include "terminal_fs.h"
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
namespace {
int inspectPath(const char *name,struct stat *st){
#ifdef ESP_PLATFORM
  return stat(name,st); // FAT and LittleFS do not implement symlinks.
#else
  return lstat(name,st);
#endif
}
}
void FileBrowser::selectMount(const char *mount) {
  endPreview();
  mount_=mount;path_[0]='/';path_[1]=0;error_[0]=0;count_=offset_=0;truncated_=next_=false;
}
bool FileBrowser::fail(const char *text) {
  snprintf(error_, sizeof(error_), "%s", text);
  return false;
}
bool FileBrowser::fullPath(const char *name, char *out, size_t size) const {
  if (name && (!*name || strpbrk(name, "/\\") || !strcmp(name, ".") ||
               !strcmp(name, "..")))
    return false;
  int n = snprintf(out, size, "%s%s%s%s", mount_, path_,
                   name && strcmp(path_, "/") ? "/" : "", name ? name : "");
  return n>=0 && size_t(n)<size && size_t(n)-strlen(mount_)<PATH_SIZE;
}
bool FileBrowser::refresh() {
  endPreview();
  count_ = 0;
  truncated_ = next_ = false;
  unsigned skipped=0;
  error_[0] = 0;
  char full[PATH_SIZE + 64];
  if (!fullPath(nullptr, full, sizeof(full)))
    return fail("Path too long");
  DIR *d = opendir(full);
  if (!d)
    return fail("Cannot read folder. Files kept.");
  int error=0;
  for(;;){
    errno=0;
    auto *item=readdir(d);
    if(!item){error=errno;break;}
    if (!strcmp(item->d_name, ".") || !strcmp(item->d_name, ".."))
      continue;
    if (strlen(item->d_name) >= NAME_SIZE) {
      truncated_ = true;
      continue;
    }
    struct stat st{};
    if (!fullPath(item->d_name, full, sizeof(full)) || inspectPath(full, &st)) {
      truncated_ = true;
      continue;
    }
    if (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode))
      continue;
    if(S_ISREG(st.st_mode) && accept_ && !accept_(item->d_name))continue;
    if(skipped<offset_){++skipped;continue;}
    if(count_==MAX_ENTRIES){next_=truncated_=true;break;}
    Entry &e = entries_[count_++];
    memcpy(e.name, item->d_name, strlen(item->d_name) + 1);
    e.directory = S_ISDIR(st.st_mode);
    e.bytes = e.directory ? 0 : st.st_size;
  }
  if(closedir(d) || error){
    count_=0;
    return fail("Folder read failed. Retry.");
  }
  for (unsigned i = 1; i < count_; ++i) {
    Entry value = entries_[i];
    unsigned j = i;
    while (j) {
      const Entry &old = entries_[j - 1];
      bool before = value.directory != old.directory
                        ? value.directory
                        : strcmp(value.name, old.name) < 0;
      if (!before)
        break;
      entries_[j] = old;
      --j;
    }
    entries_[j] = value;
  }
  return true;
}
bool FileBrowser::changeBatch(bool forward){
  if(forward&&!next_)return false;
  if(!forward&&!offset_)return false;
  unsigned old=offset_;
  offset_=forward?offset_+MAX_ENTRIES:offset_-MAX_ENTRIES;
  if(refresh() && count_)return true;
  offset_=old;return refresh();
}
bool FileBrowser::openDirectory(unsigned i) {
  const Entry *e = entry(i);
  if (!e || !e->directory)
    return fail("Select a folder");
  char next[PATH_SIZE], old[PATH_SIZE];
  int n = snprintf(next, sizeof(next), "%s%s%s", path_,
                   strcmp(path_, "/") ? "/" : "", e->name);
  if (n < 0 || (size_t)n >= sizeof(next))
    return fail("Path too long");
  strcpy(old, path_);
  strcpy(path_, next);
  unsigned previousOffset=offset_;offset_=0;
  if (refresh())
    return true;
  strcpy(path_, old);offset_=previousOffset;
  refresh();
  return fail("Cannot open folder");
}
bool FileBrowser::parent() {
  if (!strcmp(path_, "/"))
    return false;
  char *slash = strrchr(path_, '/');
  if (slash == path_)
    path_[1] = 0;
  else
    *slash = 0;
  offset_=0;return refresh();
}
bool FileBrowser::removeEntry(unsigned i) {
  const Entry *e = entry(i);
  if (!e)
    return fail("File unavailable");
  char full[PATH_SIZE + 64];
  if (!fullPath(e->name, full, sizeof(full)))
    return fail("Invalid path");
  struct stat expected{};
  if (inspectPath(full,&expected)!=0 || (!S_ISREG(expected.st_mode)&&!S_ISDIR(expected.st_mode)) || e->directory!=bool(S_ISDIR(expected.st_mode)) ||
      (!e->directory && e->bytes!=size_t(expected.st_size)) || !termfs::erase(full,expected))
    return fail("Delete failed. Folder must be empty.");
  if(!refresh())return false;
  return count_ || !offset_ || changeBatch(false);
}
bool FileBrowser::isText(unsigned i) const {
  const Entry *e = entry(i);
  if (!e || e->directory)
    return false;
  const char *ext = strrchr(e->name, '.');
  if (!ext)
    return true;
  char lower[12];
  size_t n = strlen(ext);
  if (n >= sizeof(lower))
    return false;
  for (size_t j = 0; j <= n; j++)
    lower[j] = (char)tolower((unsigned char)ext[j]);
  const char *types[] = {".txt", ".md",  ".log", ".csv", ".json",
                         ".ini", ".cfg", ".c",   ".cpp", ".h"};
  for (auto *t : types)
    if (!strcmp(t, lower))
      return true;
  return false;
}
bool FileBrowser::textPage(unsigned i, unsigned page, char *out,
                           size_t capacity, bool &more) {
  more = false;
  if (!out || capacity < TEXT_PAGE + 1)
    return fail("Preview buffer too small");
  out[0] = 0;
  if (!isText(i))
    return fail("Binary file: use Details");
  const unsigned first=page&~1u;
  if (page > entry(i)->bytes / TEXT_PAGE) return fail("Page unavailable");
  if (cachedEntry_ != i || cachedPage_ != first) {
    endPreview();
    char full[PATH_SIZE + 64];
    if (!fullPath(entry(i)->name,full,sizeof(full))) return fail("Invalid path");
    FILE *f=fopen(full,"rb");
    if (!f) return fail("Cannot open file");
    size_t n=fread(cache_,1,first?256:sizeof(cache_),f);
    bool valid=!ferror(f),binary=false;
    for(size_t j=0;j<n && j<256;++j)
      if(cache_[j]<32 && cache_[j]!='\n' && cache_[j]!='\r' && cache_[j]!='\t'){binary=true;break;}
    if (first && valid && !binary) {
      valid=fseek(f,(long)((size_t)first*TEXT_PAGE),SEEK_SET)==0;
      n=valid?fread(cache_,1,sizeof(cache_),f):0;
      valid=valid&&!ferror(f);
    }
    valid=fclose(f)==0 && valid;
    if (!valid) return fail("Read failed");
    if (binary) return fail("Binary file: use Details");
    cachedEntry_=i; cachedPage_=first; cachedBytes_=n;
  }
  size_t offset=(page-first)*TEXT_PAGE;
  size_t n=cachedBytes_>offset?cachedBytes_-offset:0;
  if(n>TEXT_PAGE)n=TEXT_PAGE;
  memcpy(out,cache_+offset,n); out[n]=0;
  more=(size_t)(page+1)*TEXT_PAGE<entry(i)->bytes;
  for (size_t j = 0; j < n; j++)
    if ((unsigned char)out[j] >= 127 ||
        (out[j] < 32 && out[j] != '\n' && out[j] != '\r' && out[j] != '\t'))
      out[j] = '?';
  return true;
}
