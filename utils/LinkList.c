#include "LinkList.h"
#include <stdlib.h>

/**
 * 创建链表
 */
LinkList *create_link_list(void)
{
    LinkList *list = (LinkList *)malloc(sizeof(LinkList));
    list->head     = NULL;
    list->tail     = NULL;
    list->length   = 0;
    return list;
}

/**
 * 添加元素
 */
void link_list_add(LinkList *list, void *data)
{
    LinkNode *node = malloc(sizeof(LinkNode));
    node->data     = data;
    node->previous = NULL;
    node->next     = NULL;

    if (list->head == NULL) {
        list->head   = node;
        list->tail   = node;
        list->length = 1;
        return;
    }

    LinkNode *previouse_tail = list->tail;
		
    previouse_tail->next     = node;
    node->previous           = previouse_tail;

    list->tail = node;
    list->length++;
    return;
}

/**
 * 删除元素
 */
void link_list_remove(LinkList *list, void *data)
{
    for (LinkNode *node = list->head; node != NULL; node = node->next) {
        if (node->data == data) {
            link_list_remove_node(list, node);
            return;
        }
    }
}

/**
 * 删除元素节点
 */
void link_list_remove_node(LinkList *list, LinkNode *node)
{
    if (node == list->head && node == list->tail) {
        list->head = NULL;
        list->tail = NULL;
        list->length--;
        free(node);
        return;
    }

    if (node == list->head) {
        list->head           = node->next;
        list->head->previous = NULL;
        list->length--;
        free(node);
        return;
    }

    if (node == list->tail) {
        list->tail       = node->previous;
        list->tail->next = NULL;
        list->length--;
        free(node);
        return;
    }

    LinkNode *pre_node = node->previous;
    if (pre_node != NULL) {
        pre_node->next = node->next;
    }

    LinkNode *next_node = node->next;
    if (next_node != NULL) {
        next_node->previous = node->previous;
    }

    list->length--;
    free(node);
}

/**
 * 遍历链表
 */
void link_list_foreach(LinkList *list, void (*callback)(void *data))
{
    for (LinkNode *node = list->head; node != NULL; node = node->next) {
        callback(node->data);
    }
}

/**
 * 遍历链表节点
 */
void link_list_foreach_node(LinkList *list, void (*callback)(LinkNode *node))
{
    for (LinkNode *node = list->head; node != NULL; node = node->next) {
        callback(node);
    }
}

/**
 * 释放链表
 */
void destroy_link_list(LinkList *list)
{
    while (list->head != NULL) link_list_remove_node(list, list->head);
    free(list);
}