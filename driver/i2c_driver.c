#include "i2c_driver.h"
#include "LinkList.h"
#include "Constant.h"
#include <string.h>
#include <stdlib.h>

I2C_HandleTypeDef I2cHandle;

typedef struct
{
    uint8_t i2c_command;
    I2C_Data_Handler handler;
} I2C_Data_Handler_Info;

static LinkList *i2c_data_handler_list = NULL;
static uint8_t I2C_Tx_Buf[I2C_DRIVER_TX_BUF_SIZE];
static uint8_t I2C_Tx_Len;     // I2C 发送数据长度
static uint8_t I2C_Tx_Index;   // I2C 发送数据索引
static uint8_t I2C_Rx_Buf[I2C_DRIVER_RX_BUF_SIZE];
static uint8_t I2C_Rx_Command;
static uint8_t I2C_Rx_Length;
static uint8_t I2C_Rx_State;
static uint8_t I2C_Rx_Index;

static void i2c_driver_rx_handler(I2C_HandleTypeDef *hi2c);
static void i2c_driver_tx_handler(I2C_HandleTypeDef *hi2c);
static void i2c_driver_dispatch_command(void);
static void i2c_driver_reset_rx_state(void);
static void i2c_driver_error_handler(I2C_HandleTypeDef *hi2c, uint32_t sr1itflags);

/**
 * 初始化 I2C 从机和中断接收状态
 */
void i2c_driver_init()
{
    // RCC时钟开启
    __HAL_RCC_I2C_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    // GPIO复用配置
    GPIO_InitTypeDef GPIO_InitStruct;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF6_I2C1;

    GPIO_InitStruct.Pin = GPIO_PIN_3;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_4;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    // I2C 配置
    I2cHandle.Instance = I2C;                                 /* I2C */
    I2cHandle.Init.ClockSpeed = 100000;                       /* I2C communication speed */
    I2cHandle.Init.DutyCycle = I2C_DUTYCYCLE_16_9;            /* I2C duty cycle */
    I2cHandle.Init.OwnAddress1 = 0x20;                        /* 7-bit address 0x10 */
    I2cHandle.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE; /* Prohibit broadcast calls */
    I2cHandle.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;     /* Allow clock extension */
    if (HAL_I2C_Init(&I2cHandle) != HAL_OK) {
        APP_ErrorHandler(2, 1);
    }
    CLEAR_BIT(I2cHandle.Instance->CR1, I2C_CR1_SWRST);

    // 中断启动优先级&使能
    HAL_NVIC_SetPriority(I2C1_IRQn, 1, 1);
    HAL_NVIC_EnableIRQ(I2C1_IRQn);

    // 设置I2C中断标志
    static uint8_t fake_buf;
    if (HAL_I2C_Slave_Receive_IT(&I2cHandle, &fake_buf, 1) != HAL_OK) {
        APP_ErrorHandler(2, 2);
    }

    i2c_data_handler_list = create_link_list();
    i2c_driver_reset_rx_state();
}

/**
 * I2C 从机驱动反初始化
 * 进入 Boot 前关闭 I2C 外设和中断，避免旧 App 中断继续打到 Boot
 */
void i2c_driver_deinit(void)
{
    HAL_NVIC_DisableIRQ(I2C1_IRQn);
    CLEAR_BIT(I2cHandle.Instance->CR1, I2C_CR1_PE);
    __HAL_RCC_I2C_CLK_DISABLE();
    i2c_driver_reset_rx_state();
}

/**
 * I2C1 中断入口
 * 负责根据主机读写方向分发收发处理
 */
void I2C1_IRQHandler(void)
{
    I2C_HandleTypeDef *hi2c = &I2cHandle;
    uint32_t sr1itflags;
    uint32_t sr2itflags;
    uint32_t itsources = READ_REG(hi2c->Instance->CR2);
    uint8_t direction = 0;

    sr2itflags = READ_REG(hi2c->Instance->SR2);
    sr1itflags = READ_REG(hi2c->Instance->SR1);
    // 判断方向
    if (I2C_CHECK_FLAG(sr2itflags, I2C_FLAG_TRA) == RESET) {
        direction = I2C_DIRECTION_TRANSMIT;
    }

    if ((I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_ADDR) != RESET) && (I2C_CHECK_IT_SOURCE(itsources, I2C_IT_EVT) != RESET)) {
        __HAL_I2C_CLEAR_FLAG(hi2c, I2C_FLAG_ADDR);
    } else if (I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_STOPF) != RESET) {
        __HAL_I2C_CLEAR_STOPFLAG(hi2c);
        i2c_driver_reset_rx_state();
    } else if (direction != I2C_DIRECTION_TRANSMIT) {
        if ((I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_TXE) != RESET) && (I2C_CHECK_IT_SOURCE(itsources, I2C_IT_BUF) != RESET) && (I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_BTF) == RESET)) {
            i2c_driver_tx_handler(hi2c);
        } else if ((I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_BTF) != RESET) && (I2C_CHECK_IT_SOURCE(itsources, I2C_IT_EVT) != RESET)) {
            i2c_driver_tx_handler(hi2c);
        }
    } else {
        if ((I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_RXNE) != RESET) && (I2C_CHECK_IT_SOURCE(itsources, I2C_IT_BUF) != RESET) && (I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_BTF) == RESET)) {
            i2c_driver_rx_handler(hi2c);
        } else if ((I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_BTF) != RESET) && (I2C_CHECK_IT_SOURCE(itsources, I2C_IT_EVT) != RESET)) {
            i2c_driver_rx_handler(hi2c);
        }
    }

    i2c_driver_error_handler(hi2c, sr1itflags);
}

/**
 * I2C 接收状态机
 * 按 FF F9 + cmd + len + payload 格式解析主机写入帧
 * @param hi2c I2C 句柄
 */
void i2c_driver_rx_handler(I2C_HandleTypeDef *hi2c)
{
    uint8_t data = (uint8_t)hi2c->Instance->DR;

    switch (I2C_Rx_State) {
        case 0:
            if (data == FRAME_HEAD_FIRST) {
                I2C_Rx_State = 1;
                I2C_Rx_Index = 0;
            }
            break;
        case 1:
            if (data == FRAME_HEAD_SECOND) {
                I2C_Rx_State = 2;
            } else if (data == FRAME_HEAD_FIRST) {
                I2C_Rx_State = 1;
            } else {
                i2c_driver_reset_rx_state();
            }
            break;
        case 2:
            I2C_Rx_Command = data;
            I2C_Rx_State = 3;
            break;
        case 3:
            I2C_Rx_Length = data;
            I2C_Rx_Index = 0;
            if (I2C_Rx_Length == 0) {
                i2c_driver_dispatch_command();
                i2c_driver_reset_rx_state();
            } else if (I2C_Rx_Length > I2C_DRIVER_RX_BUF_SIZE) {
                i2c_driver_reset_rx_state();
            } else {
                I2C_Rx_State = 4;
            }
            break;
        case 4:
            I2C_Rx_Buf[I2C_Rx_Index++] = data;
            if (I2C_Rx_Index >= I2C_Rx_Length) {
                i2c_driver_dispatch_command();
                i2c_driver_reset_rx_state();
            }
            break;
        default:
            i2c_driver_reset_rx_state();
            break;
    }
}

/**
 * I2C 发送处理
 * 将预先准备好的返回缓存按字节送出
 * @param hi2c I2C 句柄
 */
void i2c_driver_tx_handler(I2C_HandleTypeDef *hi2c)
{
    if (I2C_Tx_Len > I2C_Tx_Index) {
        hi2c->Instance->DR = I2C_Tx_Buf[I2C_Tx_Index++];
    } else {
        hi2c->Instance->DR = 0xFF;
    }
}

/**
 * 注册一个 I2C 指令处理器
 * @param i2c_command 指令字
 * @param handler 指令回调
 */
void register_i2c_data_handler(uint8_t i2c_command, I2C_Data_Handler handler)
{
    I2C_Data_Handler_Info *info = malloc(sizeof(I2C_Data_Handler_Info));
    info->i2c_command = i2c_command;
    info->handler = handler;
    link_list_add(i2c_data_handler_list, info);
}

/**
 * 设置下一次 I2C 读操作的返回数据
 * @param data 返回数据缓冲区
 * @param len 返回长度
 */
void i2c_driver_set_reply_data(const uint8_t *data, uint8_t len)
{
    if (len > I2C_DRIVER_TX_BUF_SIZE) {
        len = I2C_DRIVER_TX_BUF_SIZE;
    }

    I2C_Tx_Len = len;
    I2C_Tx_Index = 0;
    memcpy(I2C_Tx_Buf, data, len);
}

/**
 * 根据当前接收到的指令字查找并执行处理器
 */
static void i2c_driver_dispatch_command(void)
{
    LinkNode *node = i2c_data_handler_list->head;

    while (node != NULL) {
        I2C_Data_Handler_Info *info = node->data;
        if (info->i2c_command == I2C_Rx_Command) {
            info->handler(I2C_Rx_Buf, I2C_Rx_Length);
            break;
        }
        node = node->next;
    }
}

/**
 * 复位 I2C 接收状态机
 */
static void i2c_driver_reset_rx_state(void)
{
    I2C_Rx_Command = 0;
    I2C_Rx_Length = 0;
    I2C_Rx_State = 0;
    I2C_Rx_Index = 0;
}

/**
 * I2C 错误标志处理
 * 参考手册 19.3.6：
 * 1. 外部异常 Start/Stop 会触发 BERR，slave 模式下硬件会释放总线
 * 2. 主机在读完最后一个字节后给出的 NACK 会触发 AF，这是从机发送结束时的正常现象
 * 这里不再调用 HAL_I2C_ER_IRQHandler，避免其在 BERR 时将 SWRST 置位后不再释放
 */
static void i2c_driver_error_handler(I2C_HandleTypeDef *hi2c, uint32_t sr1itflags)
{
    if (I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_BERR) != RESET) {
        __HAL_I2C_CLEAR_FLAG(hi2c, I2C_FLAG_BERR);
        CLEAR_BIT(hi2c->Instance->CR1, I2C_CR1_SWRST);
        i2c_driver_reset_rx_state();
    }

    if (I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_ARLO) != RESET) {
        __HAL_I2C_CLEAR_FLAG(hi2c, I2C_FLAG_ARLO);
        i2c_driver_reset_rx_state();
    }

    if (I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_AF) != RESET) {
        __HAL_I2C_CLEAR_FLAG(hi2c, I2C_FLAG_AF);
    }

    if (I2C_CHECK_FLAG(sr1itflags, I2C_FLAG_OVR) != RESET) {
        __HAL_I2C_CLEAR_FLAG(hi2c, I2C_FLAG_OVR);
        i2c_driver_reset_rx_state();
    }
}
