/**
 ******************************************************************************
 * @file    app.c
 * @brief   USART1 原样回显：中断收、缓冲区存、主循环发
 *
 * 数据流：
 *   PA10(RX) → USART1 接收寄存器 → 接收中断 → HAL_UART_RxCpltCallback
 *            → s_rx_buf[] → App_Task() → HAL_UART_Transmit → PA9(TX)
 *
 * 关键点：
 *   1. 中断里只做"存 1 字节 + 安排下一次接收"，不做阻塞发送；
 *   2. 回调末尾必须再调用 HAL_UART_Receive_IT，否则只收到第一个字节；
 *   3. 发送在主循环里做，按批（最多 64 字节）进行，不长时间阻塞；
 *   4. 缓冲区满时丢弃新字节并计数，不覆盖尚未发送的旧数据。
 ******************************************************************************
 */
#include "app.h"
#include "usart.h"

#include <string.h>

/* 环形缓冲区：单生产者（中断写 head）单消费者（主循环写 tail） */
static uint8_t s_rx_buf[APP_RX_BUF_SIZE];
static volatile uint16_t s_rx_head;   /* 中断填写位置 */
static volatile uint16_t s_rx_tail;   /* 主循环取走位置 */
static uint8_t s_rx_byte;             /* HAL 单字节接收的落点 */

/* 统计量（仅调试观察用） */
static volatile uint32_t s_rx_total;
static volatile uint32_t s_tx_total;
static volatile uint32_t s_rx_overflow;
/* 回显延时相关：首个待发字节到达时刻 / 当前延时（可运行中修改） */
static volatile uint32_t s_pending_since;
static volatile uint8_t  s_pending_active;
static volatile uint32_t s_echo_delay_ms = APP_ECHO_DELAY_MS;

/* 下标前进一格（缓冲区大小是 2 的幂，用位与代替取模） */
static uint16_t App_NextIndex(uint16_t index)
{
    return (uint16_t)((index + 1U) & (APP_RX_BUF_SIZE - 1U));
}

/* 写入 PF6 之类的外设不在这里；本文件只负责串口 */

void App_Init(void)
{
    static const uint8_t banner[] = APP_BANNER_TEXT "\r\n";

    s_rx_head = 0U;
    s_rx_tail = 0U;
    s_rx_total = 0U;
    s_tx_total = 0U;
    s_rx_overflow = 0U;

    /* 启动提示：一行文字 + CR LF，用阻塞发送，此时还没有业务数据 */
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)banner,
                            (uint16_t)(sizeof(banner) - 1U), APP_TX_TIMEOUT_MS);

    /* 第一次"安排接收"：只登记任务，函数立即返回，数据来了才进中断 */
    (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1U);
}

void App_Task(void)
{
    uint16_t head;
    uint16_t tail;
    uint16_t pending;
    uint16_t batch;
    uint16_t part1;
    uint16_t sent;

    head = s_rx_head;
    tail = s_rx_tail;

    /* 计算缓冲区中已有字节数（head 可能已经绕过一圈） */
    if (head >= tail)
    {
        pending = (uint16_t)(head - tail);
    }
    else
    {
        pending = (uint16_t)(APP_RX_BUF_SIZE - tail + head);
    }

    if (pending == 0U)
    {
        s_pending_active = 0U;      /* 缓冲区空了：下一个字节重新开始计时 */
        return;
    }

    /* 延时回显：从"这一批的第一个字节到达"开始计时，等够再发 */
    if (s_pending_active == 0U)
    {
        s_pending_since  = HAL_GetTick();
        s_pending_active = 1U;
    }

    if ((uint32_t)(HAL_GetTick() - s_pending_since) < s_echo_delay_ms)
    {
        return;
    }

    batch = (pending > APP_TX_BATCH_MAX) ? APP_TX_BATCH_MAX : pending;

    /* 数据可能跨越缓冲区末尾，拆成最多两段连续内存发送 */
    part1 = (uint16_t)(APP_RX_BUF_SIZE - tail);
    if (part1 > batch)
    {
        part1 = batch;
    }

    if (HAL_UART_Transmit(&huart1, &s_rx_buf[tail], part1, APP_TX_TIMEOUT_MS) != HAL_OK)
    {
        return;   /* 发送失败就先不推进 tail，下一轮再试 */
    }
    sent = part1;

    if (sent < batch)
    {
        if (HAL_UART_Transmit(&huart1, &s_rx_buf[0], (uint16_t)(batch - sent),
                              APP_TX_TIMEOUT_MS) == HAL_OK)
        {
            sent = batch;
        }
    }

    /* 只有确认发出去的字节才从缓冲区移除 */
    s_rx_tail = (uint16_t)((tail + sent) & (APP_RX_BUF_SIZE - 1U));
    s_tx_total += sent;

    /* 发完之后缓冲区若已空，下一批重新计时 */
    if (s_rx_tail == s_rx_head)
    {
        s_pending_active = 0U;
    }
}

/* --------------------------------------------------------------------------
 * HAL 回调：接收完成
 * 这里运行在中断上下文，保持简短：存字节 → 更新 head → 重新安排接收
 * ------------------------------------------------------------------------ */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    uint16_t head;
    uint16_t next;

    if ((huart == NULL) || (huart->Instance != USART1))
    {
        return;
    }

    head = s_rx_head;
    next = App_NextIndex(head);

    if (next != s_rx_tail)
    {
        s_rx_buf[head] = s_rx_byte;
        __DMB();                 /* 先写数据，再公开新的 head */
        s_rx_head = next;
        s_rx_total++;
    }
    else
    {
        s_rx_overflow++;         /* 缓冲区满：丢弃新字节，保留旧数据 */
    }

    /* 关键：不重新安排，就只收到第一个字节 */
    (void)HAL_UART_Receive_IT(huart, &s_rx_byte, 1U);
}

/* 出错（帧错误/溢出/噪声）后接收任务会被 HAL 中止，这里重新安排 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if ((huart != NULL) && (huart->Instance == USART1))
    {
        (void)HAL_UART_Receive_IT(huart, &s_rx_byte, 1U);
    }
}

/* --------------------------------------------------------------------------
 * 统计量读取（调试器观察 s_rx_total / s_tx_total / s_rx_overflow）
 * ------------------------------------------------------------------------ */
void App_SetEchoDelay(uint32_t delay_ms)
{
    if (delay_ms > APP_ECHO_DELAY_MAX_MS)
    {
        delay_ms = APP_ECHO_DELAY_MAX_MS;
    }
    s_echo_delay_ms = delay_ms;
    s_pending_active = 0U;      /* 让新延时立即生效，重新计时 */
}

uint32_t App_GetEchoDelay(void)
{
    return s_echo_delay_ms;
}
uint32_t App_GetRxTotal(void)
{
    return s_rx_total;
}

uint32_t App_GetTxTotal(void)
{
    return s_tx_total;
}

uint32_t App_GetRxOverflow(void)
{
    return s_rx_overflow;
}

uint16_t App_GetPending(void)
{
    uint16_t head = s_rx_head;
    uint16_t tail = s_rx_tail;

    return (head >= tail) ? (uint16_t)(head - tail)
                          : (uint16_t)(APP_RX_BUF_SIZE - tail + head);
}
