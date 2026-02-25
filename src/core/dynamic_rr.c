#include <dynamic_rr.h>
#include <platform.h>
#include <vm.h>
#include <scheduler.h>
// 非线性时间片响应函数（核心创新点）
static double ipc_response_curve(double ipc) {
    // 将ipc平移缩放后进入tanh，输出范围大致在[0.5, 1.5]左右
    return 1.0 + 0.5 * tanh((ipc - 1.0) * 2.0);
}
// 指数加权移动平均（带趋势预测）
static double calculate_ewma_with_trend(struct dynamic_rr *rr) {
    double alpha = 0.7;
    // 修正点：从最新有效数据开始计算（注意负数取模技巧）
    double ewma = rr->ipc_history[(rr->hist_index - 1 + IPC_HISTORY_SIZE) % IPC_HISTORY_SIZE];
    double trend = 0.0;
    
    for (int i = 1; i < IPC_HISTORY_SIZE; ++i) {
        int idx = (rr->hist_index - 1 - i + IPC_HISTORY_SIZE) % IPC_HISTORY_SIZE;
        ewma = alpha * rr->ipc_history[idx] + (1 - alpha) * ewma;
        // 根据历史波动调整趋势系数
        double dynamic_coeff = 0.2 / (1.0 + fabs(trend));
        trend += dynamic_coeff * (ewma - rr->ipc_history[idx]);
    }
    
    rr->predicted_trend = trend;
    return ewma;
}

// 动态时间片计算（创新算法）
void update_dynamic_ts(struct dynamic_rr *rr) {
    // 计算EWMA和趋势（最大限制±0.5）
    double ewma = calculate_ewma_with_trend(rr);
    double predicted_ipc = ewma + fmax(fmin(rr->predicted_trend, 0.5), -0.5);
    
    // 应用响应曲线
    double ts_factor = ipc_response_curve(predicted_ipc);
    double new_ts = rr->current_ts_ms * ts_factor;

    // 动态惯性调整（根据IPC变化率自适应）
    double delta = fabs(predicted_ipc - ewma);
    double alpha = 0.3 + 0.5 * delta; // 波动大时响应更快
    new_ts = alpha * new_ts + (1-alpha) * rr->current_ts_ms;
    
    // 边界保护 + 平滑过渡
    new_ts = fmax(fmin(new_ts, MAX_TS_MS), MIN_TS_MS);
    rr->current_ts_ms = new_ts * 0.9 + rr->current_ts_ms * 0.1; // 额外平滑
    long long tmp = (long long) rr->current_ts_ms;
    //printk("vm->id = %d, rr->current_ts_ms = %d\n", cpu()->vcpu->vm->id, tmp);
}

double caculate_ipc(struct dynamic_rr *rr) {
    return (double)rr->instret / (double)rr->cycle;
}

// 更新VM的IPC历史记录（模拟PMU采样）
double update_ipc_history(struct dynamic_rr *rr) {
    double new_ipc = caculate_ipc(rr);
    rr->ipc_history[rr->hist_index] = new_ipc;
    rr->hist_index = (rr->hist_index + 1) % IPC_HISTORY_SIZE;
    // if(cpu()->scheduler->priority == 2)
    //     printk("vm->id = %d, instret = %lu, cycle = %lu ||||||||||||||||||,\n", cpu()->vcpu->vm->id, rr->instret, rr->cycle);
    return new_ipc;
    
}
size_t caculate_cycles(double ts_ms) {
    size_t freq_hz = platform.freq_hz;
    size_t cycles = (size_t)(ts_ms * (freq_hz / 1000.0));
    return cycles;
}