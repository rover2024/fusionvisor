#include <string.h>
#include <map.h>

// 简单哈希函数：对 key 取模
unsigned int hash(int key) {
    return key % TABLE_SIZE;
}


void init_map(Map *map) {
    size_t size = TABLE_SIZE * sizeof(Entry*);
    size = ALIGN(size, PAGE_SIZE);
    map->table = mem_alloc_page(NUM_PAGES(size), SEC_HYP_GLOBAL, false);
    if (map->table  == NULL) {
        ERROR("map init fail\n");
    }
    memset((void*)map->table, 0, size);
}


void map_put(Map *map, int key, struct list *list) {
    unsigned int index = hash(key);
    Entry *entry = map->table[index];

    while (entry != NULL) {
        if (entry->key == key) {
            entry->value = list;
            return;
        }
        entry = entry->next;
    }
    size_t size = sizeof(Entry);
    size = ALIGN(size, PAGE_SIZE);
    entry = mem_alloc_page(NUM_PAGES(size), SEC_HYP_GLOBAL, false);
    if (entry  == NULL) {
        ERROR("creat map.entry fail\n");
    }
    entry->key = key;
    entry->value = list;
    entry->next = map->table[index];
    map->table[index] = entry;
}

struct list* map_get(Map *map, int key) {
    unsigned int index = hash(key);
    Entry *entry = map->table[index];

    while (entry != NULL) {
        if (entry->key == key)
            return entry->value;
        entry = entry->next;
    }
    return NULL;
}