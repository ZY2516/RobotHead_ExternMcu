#include "task_manager.h"
#include "LinkList.h"
#include <stdlib.h>

static LinkList *task_list = NULL;
static timestamp_ms_getter_t timestamp_getter = NULL;

/**
 * 初始化任务管理器
 * @param getter 毫秒时间戳获取函数
 */
void task_manager_init(timestamp_ms_getter_t getter)
{
    timestamp_getter = getter;
    task_list = create_link_list();
}

/**
 * 添加一个调度任务
 * @param func 任务函数
 * @param ms 调度周期，单位 ms
 * @param isRepeat 是否重复执行
 * @param runImmediately 是否立即执行一次
 * @return 创建后的任务句柄
 */
task_info_t *task_manager_add(task_func_t func, uint32_t ms, bool isRepeat, bool runImmediately)
{
    task_info_t *task = (task_info_t *)malloc(sizeof(task_info_t));

    task->func = func;
    task->interval = ms;
    task->isRepeat = isRepeat;
    task->lastExecTime = runImmediately ? 0 : timestamp_getter();

    link_list_add(task_list, (void *)task);
    return task;
}

/**
 * 从任务管理器中移除一个任务
 * @param task 任务句柄
 */
void task_manager_remove(task_info_t *task)
{
    link_list_remove(task_list, (void *)task);
    free(task);
}

/**
 * 执行一次任务轮询
 * 满足执行间隔的任务会在本次调用中运行
 */
void task_manager_exec(void)
{
    uint64_t now = timestamp_getter();
    LinkNode *node = task_list->head;

    while (node != NULL) {
        task_info_t *task = node->data;
        LinkNode *current_node = node;

        node = node->next;

        if (task->lastExecTime == 0 || ((now > task->lastExecTime) && ((now - task->lastExecTime) >= task->interval))) {
            task->func();
            task->lastExecTime = now;

            if (!task->isRepeat) {
                link_list_remove_node(task_list, current_node);
                free(task);
            }
        }
    }
}
