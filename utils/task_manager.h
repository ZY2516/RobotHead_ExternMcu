#ifndef __TASK_MANAGER_H__
#define __TASK_MANAGER_H__

#include <stdbool.h>
#include <stdint.h>

/**
 * 任务函数指针
 */
typedef void (*task_func_t)(void);

/**
 * 时间戳获取函数指针
 */
typedef uint64_t (*timestamp_ms_getter_t)(void);

typedef struct
{
    bool isRepeat;         // 是否重复执行
    task_func_t func;      // 任务函数
    uint32_t interval;     // 间隔时间，单位ms
    uint64_t lastExecTime; // 上次执行时间
} task_info_t;

/**
 * 初始化任务管理器
 * @param timestamp_getter 时间戳获取函数
 */
void task_manager_init(timestamp_ms_getter_t timestamp_getter);

/**
 * 添加一个任务
 * @param func 任务函数
 * @param ms 时间间隔
 * @param isRepeat 是否重复执行
 * @param runImmediately 是否立即执行一次
 * @return 任务句柄
 */
task_info_t *task_manager_add(task_func_t func, uint32_t ms, bool isRepeat, bool runImmediately);

/**
 * 移除一个任务
 * @param task 任务句柄
 */
void task_manager_remove(task_info_t *task);

/**
 * 执行任务调度
 */
void task_manager_exec(void);

#endif
