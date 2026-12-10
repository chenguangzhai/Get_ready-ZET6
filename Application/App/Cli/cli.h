#ifndef __CLI_H
#define __CLI_H

#include <stdint.h>

/* 一行命令的最大字节数（含结尾 '\0'）。
   超过这个长度的整行会被丢弃并回提示，不会写穿缓冲。 */
#define CLI_LINE_MAX      64U

void Cli_Init(void);
void Cli_Task(void);

#endif
