/* Malvina OS (О5.6): copying and removing trees, for cp, mv, rm */
#ifndef TREE_H
#define TREE_H
char **dir_names(const char *dir, int all, int *n);   /* sorted, malloc'd (free_names); NULL: errno */
void free_names(char **v, int n);
int copy_tree(const char *from, const char *to, int recurse);   /* 0, or 1 after a message */
int remove_tree(const char *p, int recurse, int force);         /* 0, or 1 after a message */
const char *target_of(const char *src, const char *dst, int dst_dir, char **own);   /* dst, or dst/base(src) */
#endif
