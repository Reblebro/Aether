#ifndef SETH_CORE_H
#define SETH_CORE_H
#include <stddef.h>
#define URL_MAX 8192
#define TAB_MAX 500
#define SETH_ORIGIN "https://reblebro4200.tailf64164.ts.net"
/* Explicit URLs never enter the custom namespace. */
int resolve(const char *input, char *out, size_t n, int *alias);
int resolve_input(const char *input,char *out,size_t n,int *alias);
int valid_web_url(const char *input);
int same_public_origin(const char *url);
int secure_web_url(const char *uri);
int private_directory(const char *path);
int navigation_allowed(const char *uri);
int duplicate_navigation(const char *target,const char *current,int loading);
int save_urls(const char *path, const char *const *urls, size_t count);
size_t read_urls(const char *path, char (*urls)[URL_MAX], size_t cap);
int save_checkpoint(const char *path,const char *const *urls,size_t count,size_t selected);
size_t read_checkpoint(const char *path,char (*urls)[URL_MAX],size_t cap,size_t *selected);
#endif
