#include <storage/storage.h>
#include <furi/core/string.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#define STORAGE_EXT_HOST "/home/pi/flipperpi/sd_root"
#define STORAGE_INT_HOST "/home/pi/flipperpi/int_root"

struct Storage {
    int dummy;
};

struct File {
    FILE* fp;
    DIR* dir;
    FS_Error error;
    int internal_error;
    bool is_dir;
};

static bool map_path(const char* vpath, char* out, size_t out_size) {
    if (!vpath || !out || out_size == 0) return false;
    const char* root = NULL;
    const char* rel = "";
    if (strcmp(vpath, "/ext") == 0 || strncmp(vpath, "/ext/", 5) == 0) {
        root = STORAGE_EXT_HOST;
        rel = (vpath[4] == '/') ? vpath + 5 : "";
    } else if (strcmp(vpath, "/any") == 0 || strncmp(vpath, "/any/", 5) == 0) {
        root = STORAGE_EXT_HOST;
        rel = (vpath[4] == '/') ? vpath + 5 : "";
    } else if (strcmp(vpath, "/int") == 0 || strncmp(vpath, "/int/", 5) == 0) {
        root = STORAGE_INT_HOST;
        rel = (vpath[4] == '/') ? vpath + 5 : "";
    } else {
        return false;
    }
    if (strstr(rel, "..") != NULL) return false;
    if (rel[0] == '\0') {
        snprintf(out, out_size, "%s", root);
    } else {
        snprintf(out, out_size, "%s/%s", root, rel);
    }
    return true;
}

File* storage_file_alloc(Storage* storage) {
    (void)storage;
    File* f = calloc(1, sizeof(File));
    return f;
}

void storage_file_free(File* file) {
    if (!file) return;
    if (file->fp) {
        fclose(file->fp);
        file->fp = NULL;
    }
    if (file->dir) {
        closedir(file->dir);
        file->dir = NULL;
    }
    free(file);
}

bool storage_file_truncate(File* file) {
    if (!file || !file->fp) return false;
    fflush(file->fp);
    long pos = ftell(file->fp);
    if (pos < 0) return false;
    if (ftruncate(fileno(file->fp), (off_t)pos) != 0) {
        file->internal_error = errno;
        file->error = FSE_INTERNAL;
        return false;
    }
    file->error = FSE_OK;
    return true;
}

bool storage_file_open(File* file, const char* path, FS_AccessMode access_mode, FS_OpenMode open_mode) {
    if (!file) return false;
    char host[PATH_MAX];
    if (!map_path(path, host, sizeof(host))) {
        file->error = FSE_INVALID_NAME;
        return false;
    }
    const char* mode = "rb";
    bool r = (access_mode & FSAM_READ) != 0;
    bool w = (access_mode & FSAM_WRITE) != 0;
    if (open_mode == FSOM_CREATE_ALWAYS) {
        mode = r ? "w+b" : "wb";
    } else if (open_mode == FSOM_OPEN_APPEND) {
        mode = r ? "a+b" : "ab";
    } else if (open_mode == FSOM_OPEN_ALWAYS) {
        if (access(host, F_OK) == 0) mode = w ? (r ? "r+b" : "r+b") : "rb";
        else mode = r ? "w+b" : "wb";
    } else {
        mode = (r && w) ? "r+b" : (w ? "wb" : "rb");
    }
    file->fp = fopen(host, mode);
    if (!file->fp) {
        file->internal_error = errno;
        file->error = (errno == ENOENT) ? FSE_NOT_EXIST : FSE_INTERNAL;
        return false;
    }
    file->is_dir = false;
    file->error = FSE_OK;
    return true;
}

bool storage_file_close(File* file) {
    if (!file) return false;
    if (file->fp) {
        fclose(file->fp);
        file->fp = NULL;
    }
    return true;
}

bool storage_file_is_open(File* file) {
    return file && (file->fp != NULL || file->dir != NULL);
}

size_t storage_file_read(File* file, void* buff, size_t bytes_to_read) {
    if (!file || !file->fp || !buff) return 0;
    return fread(buff, 1, bytes_to_read, file->fp);
}

size_t storage_file_write(File* file, const void* buff, size_t bytes_to_write) {
    if (!file || !file->fp || !buff) return 0;
    return fwrite(buff, 1, bytes_to_write, file->fp);
}

bool storage_file_seek(File* file, uint32_t offset, bool from_start) {
    if (!file || !file->fp) return false;
    return fseek(file->fp, (long)offset, from_start ? SEEK_SET : SEEK_CUR) == 0;
}

uint64_t storage_file_tell(File* file) {
    if (!file || !file->fp) return 0;
    long pos = ftell(file->fp);
    return pos < 0 ? 0 : (uint64_t)pos;
}

uint64_t storage_file_size(File* file) {
    if (!file || !file->fp) return 0;
    struct stat st;
    if (fstat(fileno(file->fp), &st) != 0) return 0;
    return (uint64_t)st.st_size;
}

bool storage_file_eof(File* file) {
    return !file || !file->fp || feof(file->fp) != 0;
}

bool storage_file_sync(File* file) {
    if (!file || !file->fp) return false;
    return fflush(file->fp) == 0;
}

FS_Error storage_file_get_error(File* file) {
    return file ? file->error : FSE_INVALID_PARAMETER;
}

bool storage_dir_open(File* file, const char* path) {
    if (!file) return false;
    char host[PATH_MAX];
    if (!map_path(path, host, sizeof(host))) {
        file->error = FSE_INVALID_NAME;
        return false;
    }
    file->dir = opendir(host);
    if (!file->dir) {
        file->error = (errno == ENOENT) ? FSE_NOT_EXIST : FSE_INTERNAL;
        return false;
    }
    file->is_dir = true;
    file->error = FSE_OK;
    return true;
}

bool storage_dir_close(File* file) {
    if (!file) return false;
    if (file->dir) {
        closedir(file->dir);
        file->dir = NULL;
    }
    return true;
}

bool storage_dir_read(File* file, FileInfo* fileinfo, char* name, const uint16_t name_length) {
    if (!file || !file->dir) return false;
    struct dirent* ent;
    while ((ent = readdir(file->dir)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        if (name && name_length > 0) {
            snprintf(name, name_length, "%s", ent->d_name);
        }
        if (fileinfo) {
            memset(fileinfo, 0, sizeof(FileInfo));
            if (ent->d_type == DT_DIR) {
                fileinfo->flags |= FSF_DIRECTORY;
            }
        }
        return true;
    }
    return false;
}

FS_Error storage_common_stat(Storage* storage, const char* path, FileInfo* fileinfo) {
    (void)storage;
    char host[PATH_MAX];
    if (!map_path(path, host, sizeof(host))) return FSE_INVALID_NAME;
    struct stat st;
    if (stat(host, &st) != 0) return FSE_NOT_EXIST;
    if (fileinfo) {
        memset(fileinfo, 0, sizeof(FileInfo));
        fileinfo->size = (uint64_t)st.st_size;
        if (S_ISDIR(st.st_mode)) fileinfo->flags |= FSF_DIRECTORY;
    }
    return FSE_OK;
}

bool storage_common_exists(Storage* storage, const char* path) {
    return storage_common_stat(storage, path, NULL) == FSE_OK;
}

FS_Error storage_common_mkdir(Storage* storage, const char* path) {
    (void)storage;
    char host[PATH_MAX];
    if (!map_path(path, host, sizeof(host))) return FSE_INVALID_NAME;
    if (mkdir(host, 0755) != 0) {
        return (errno == EEXIST) ? FSE_EXIST : FSE_INTERNAL;
    }
    return FSE_OK;
}

FS_Error storage_common_remove(Storage* storage, const char* path) {
    (void)storage;
    char host[PATH_MAX];
    if (!map_path(path, host, sizeof(host))) return FSE_INVALID_NAME;
    if (remove(host) != 0) {
        return (errno == ENOENT) ? FSE_NOT_EXIST : FSE_INTERNAL;
    }
    return FSE_OK;
}

FS_Error storage_common_rename(Storage* storage, const char* old_path, const char* new_path) {
    (void)storage;
    char h1[PATH_MAX], h2[PATH_MAX];
    if (!map_path(old_path, h1, sizeof(h1)) || !map_path(new_path, h2, sizeof(h2))) {
        return FSE_INVALID_NAME;
    }
    return rename(h1, h2) == 0 ? FSE_OK : FSE_INTERNAL;
}

FS_Error storage_common_fs_info(
    Storage* storage,
    const char* fs_path,
    uint64_t* total_space,
    uint64_t* free_space) {
    (void)storage;
    char host[PATH_MAX];
    if (!map_path(fs_path, host, sizeof(host))) return FSE_INVALID_NAME;
    struct statvfs vfs;
    if (statvfs(host, &vfs) != 0) return FSE_INTERNAL;
    if (total_space) *total_space = (uint64_t)vfs.f_blocks * (uint64_t)vfs.f_frsize;
    if (free_space) *free_space = (uint64_t)vfs.f_bavail * (uint64_t)vfs.f_frsize;
    return FSE_OK;
}

FS_Error storage_sd_status(Storage* storage) {
    (void)storage;
    return FSE_OK;
}

void storage_common_resolve_path_and_ensure_app_directory(Storage* storage, FuriString* path) {
    (void)storage;
    (void)path;
}
