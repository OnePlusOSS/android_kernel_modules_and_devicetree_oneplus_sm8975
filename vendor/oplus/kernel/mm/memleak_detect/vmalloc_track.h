#ifndef VMALLOC_TRACK_H
#define VMALLOC_TRACK_H

int __init create_vmalloc_debug(struct proc_dir_entry *parent);
void vmalloc_debug_exit(void);

#endif
