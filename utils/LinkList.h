#ifndef __LINK_LIST_H__
#define __LINK_LIST_H__

#include <stdint.h>
#include <stdio.h>

typedef struct LinkNode
{
    void *data;
    struct LinkNode *previous;
    struct LinkNode *next;
} LinkNode;

typedef struct
{
    LinkNode *head;
    LinkNode *tail;
    unsigned length;
} LinkList;

/**
 * 创建链表
 */
LinkList *create_link_list(void);

/**
 * 添加元素
 */
void link_list_add(LinkList *list, void *data); 

/**
 * 删除元素
 */
void link_list_remove(LinkList *list, void *data);

/**
 * 删除元素节点
 */
void link_list_remove_node(LinkList *list, LinkNode *node);

/**
 * 遍历链表
 */
void link_list_foreach(LinkList *list, void (*callback)(void *data));

/**
 * 遍历链表节点
 */
void link_list_foreach_node(LinkList *list, void (*callback)(LinkNode *node));

/**
 * 释放链表
 */
void destroy_link_list(LinkList *list);

#endif