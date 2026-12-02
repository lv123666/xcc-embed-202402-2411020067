/**
 ******************************************************************************
 * @file    app.h
 * @brief   串口双向通信（原样回显）应用层：环形缓冲区 + 启动提示 + 主循环发送
 *
 * 结构：
 *   USART1 接收中断（HAL_UART_RxCpltCallback）
 *        └─ 取走 1 字节，存入环形缓冲区，再安排下一次接收
 *   main 的 while(1) → App_Task()
 *        └─ 从缓冲区取最多 APP_TX_BATCH_MAX 字节，用 HAL_UART_Transmit 发出
 *
 * 缓冲区容量 1024 字节，用 head==tail 表示空，所以最多暂存 1023 字节。
 ******************************************************************************
 */
#ifndef __APP_H__
#define __APP_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* ---------- 可调参数（报告里用到的所有"魔法数"都集中在这里） ---------- */

/** 接收环形缓冲区大小，必须是 2 的幂，且不超过 65536 */
#define APP_RX_BUF_SIZE         1024U

/** 主循环一次最多发送多少字节（分批发送，避免长时间霸占 CPU） */
#define APP_TX_BATCH_MAX        64U

/** HAL_UART_Transmit 的超时，单位 ms；115200 下 64 字节约 5.6 ms */
#define APP_TX_TIMEOUT_MS       100U

/** 回显延时（ms）：收到数据后等这么久再回发，0 表示立即回显 */
#define APP_ECHO_DELAY_MS       500U

/** 回显延时的上限，避免设成离谱的值把缓冲区拖爆 */
#define APP_ECHO_DELAY_MAX_MS   10000U
/** 上电启动提示的文字（后面自动补 CR LF 两个字节 0x0D 0x0A） */
#define APP_BANNER_TEXT         "STM32 UART echo ready"

/* ---------- 编译期检查 ---------- */

#if (APP_RX_BUF_SIZE < 2U) || (APP_RX_BUF_SIZE > 65536U)
#error "APP_RX_BUF_SIZE 必须在 2..65536 之间"
#endif

#if ((APP_RX_BUF_SIZE & (APP_RX_BUF_SIZE - 1U)) != 0U)
#error "APP_RX_BUF_SIZE 必须是 2 的幂，才能用位与代替取模"
#endif

#if (APP_ECHO_DELAY_MS > APP_ECHO_DELAY_MAX_MS)
#error "APP_ECHO_DELAY_MS 不能超过 APP_ECHO_DELAY_MAX_MS"
#endif

#if (APP_TX_BATCH_MAX >= APP_RX_BUF_SIZE)
#error "APP_TX_BATCH_MAX 必须小于缓冲区大小，否则分批发送没有意义"
#endif

/* ---------- 对外接口 ---------- */

/** 发送启动提示，并安排第一次接收（在 MX_USART1_UART_Init 之后调用一次） */
void App_Init(void);

/** 主循环任务：把缓冲区里的数据原样发回电脑（非阻塞地"有多少发多少"） */
void App_Task(void);

/** 运行中修改回显延时（ms），便于用调试器现场演示不同延时 */
void App_SetEchoDelay(uint32_t delay_ms);

/** 读取当前回显延时（ms） */
uint32_t App_GetEchoDelay(void);
/** 统计量，便于用调试器观察（也用于报告中的实测证据） */
uint32_t App_GetRxTotal(void);      /**< 累计收到的字节数 */
uint32_t App_GetTxTotal(void);      /**< 累计发回的字节数 */
uint32_t App_GetRxOverflow(void);   /**< 缓冲区满而丢弃的字节数 */
uint16_t App_GetPending(void);      /**< 当前缓冲区里还没发走的字节数 */

#ifdef __cplusplus
}
#endif

#endif /* __APP_H__ */
