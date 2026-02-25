#ifndef __DYNAMIC_RR_H__
#define __DYNAMIC_RR_H__

#include <fusionvisor.h>

#include <math.h>



#define IPC_HISTORY_SIZE 100  // 基于最近5次IPC采样
#define BASE_TS_MS 15.0    // 基准时间片
#define MIN_TS_MS 5.0     // 最小时间片
#define MAX_TS_MS 50.0     // 最大时间片
#define TREND_FACTOR 0.3   // 趋势敏感度

#define IPC_COUNT 100

struct dynamic_rr{
    double ipc_history[IPC_HISTORY_SIZE];  // 环形缓冲区存储IPC历史
    int hist_index;                       // 当前写入位置
    double predicted_trend;                // 预测的IPC变化趋势
    double current_ts_ms;                  // 当前分配的时间片

    int count;
    size_t cycle;
    size_t instret;
};
void update_dynamic_ts(struct dynamic_rr *rr);
double update_ipc_history(struct dynamic_rr *rr);
size_t caculate_cycles(double ts_ms);
double caculate_ipc(struct dynamic_rr *rr);

/*
int main() {
    VMContext vms[MAX_VMS];
    const double base_freq = 2.4e9;  // 假设CPU 2.4GHz
    
    // 初始化VM上下文
    for (int i = 0; i < MAX_VMS; ++i) {
        vms[i].vm_id = i + 1;
        vms[i].current_ts_ms = BASE_TS_MS;
        vms[i].hist_index = 0;
        for (int j = 0; j < IPC_HISTORY_SIZE; ++j) {
            vms[i].ipc_history[j] = 1.0f;  // 初始IPC=1.0
        }
    }

    plot_response_curve();  // 展示响应曲线

    // 模拟运行（10个调度周期）
    for (int t = 0; t < 10; ++t) {
        printf("\n=== Scheduling Round %d ===\n", t + 1);
        
        for (int i = 0; i < MAX_VMS; ++i) {
            // 生成模拟IPC数据（实际应从PMU读取）
            double noise = 0.2f * ((double)rand()/RAND_MAX - 0.5f);
            double base_ipc = 0.5f + (i * 0.5f);  // 不同VM有不同的基准IPC
            double ipc = base_ipc + noise;
            
            update_ipc_history(&vms[i], ipc);
            vms[i].current_ts_ms = calculate_dynamic_ts(&vms[i]);
            
            printf("VM%d: RawIPC=%.2f -> TS=%.2fms\n",
                   vms[i].vm_id, ipc, vms[i].current_ts_ms);
        }
    }

    return 0;
}*/

#endif /* __DYNAMIC_RR_H__ */
