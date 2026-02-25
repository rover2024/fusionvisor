#ifndef __MAP_H
#define __MAP_H


#include <fusionvisor.h>
#include <list.h>

#define TABLE_SIZE 101  // 哈希表大小（质数更好）
// 键值对节点结构
typedef struct Entry {
    int key;
    struct list *value;
    struct Entry *next;
} Entry;

// Map结构体
typedef struct {
    Entry **table;
} Map;

unsigned int hash(int key);
void init_map(Map *map);
struct list* map_get(Map *map, int key);
void map_put(Map *map, int key, struct list *value);
#endif /* __MAP_H */