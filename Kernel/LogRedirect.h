//
//  LogRedirect.h
//  把 stderr 重定向到文件 + UI
//
//  为什么需要这个：
//    ClearSword 的所有日志都用 LOG() / LOG_ERR() 宏，
//    它们都是 fprintf(stderr, ...)
//    iOS App 的 stderr 默认被系统吞掉，而且手机 panic 重启后日志全丢
//    所以必须：
//      ① 把 stderr 重定向到文件
//      ② 每次写完立即 fsync（防止 panic 丢数据）
//      ③ 同时把内容送进 UI
//

#ifndef LogRedirect_h
#define LogRedirect_h

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*AXLogCallback)(const char *line);

/// 开始重定向
/// @param filePath  日志文件路径（App 沙盒里的）
/// @param cb        每行日志的回调（可为 NULL）
/// @return 0 成功
int AXLogRedirectStart(const char *filePath, AXLogCallback cb);

/// 停止重定向
void AXLogRedirectStop(void);

/// 强制 flush（关键：panic 前要保证落盘）
void AXLogRedirectFlush(void);

/// 获取当前的日志文件路径
const char *AXLogRedirectFilePath(void);

/// 手动写一行日志（同时进文件和 UI）
void AXLog(const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* LogRedirect_h */
