#pragma once
#include <stddef.h>
#include "../../lcd_profile.h"
class FileBrowser {
public:
  static constexpr unsigned MAX_ENTRIES = 128, NAME_SIZE = 256, PATH_SIZE = 256,
                            TEXT_PAGE = FRESLEST_LCD_MODEL==9341?552:768;
  struct Entry {
    char name[NAME_SIZE];
    size_t bytes;
    bool directory;
  };
  using Filter=bool(*)(const char *);
  explicit FileBrowser(const char *mount = "/littlefs", Filter accept=nullptr)
    : mount_(mount), accept_(accept) {}
  void selectMount(const char *mount);
  bool refresh();
  bool changeBatch(bool forward);
  bool hasNextBatch() const { return next_; }
  unsigned offset() const { return offset_; }
  bool openDirectory(unsigned);
  bool parent();
  bool removeEntry(unsigned);
  bool isText(unsigned) const;
  bool entryPath(unsigned i,char *dest,size_t cap) const {
    const Entry *e=entry(i);
    return e && !e->directory && fullPath(e->name,dest,cap);
  }
  void endPreview() { cachedEntry_=MAX_ENTRIES; }
  bool textPage(unsigned, unsigned, char *, size_t, bool &);
  const Entry *entry(unsigned i) const {
    return i < count_ ? &entries_[i] : nullptr;
  }
  unsigned count() const { return count_; }
  const char *path() const { return path_; }
  const char *error() const { return error_; }
  bool truncated() const { return truncated_; }

private:
  const char *mount_;
  Filter accept_;
  char path_[PATH_SIZE] = "/", error_[96] = {};
  Entry entries_[MAX_ENTRIES]{};
  unsigned count_ = 0;
  bool truncated_ = false, next_ = false;
  unsigned offset_=0;
  unsigned cachedEntry_=MAX_ENTRIES, cachedPage_=0;
  size_t cachedBytes_=0;
  unsigned char cache_[2*TEXT_PAGE];
  bool fullPath(const char *, char *, size_t) const;
  bool fail(const char *);
};
