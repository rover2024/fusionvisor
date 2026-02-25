
 #ifndef __SCHEDULER_H__
 #define __SCHEDULER_H__
 
 #include <fusionvisor.h>
 #include <scheduler_done.h>
 
enum {SCHED_LOW_PRIORITY = 0, SCHED_MID_PRIORITY = 1, SCHED_HIGH_PRIORITY = 2};
enum {SCHED_ALGO_FIFO = 0};
enum SCHEDULER_MSG_EVENTS {REALLOCATE_CPU_DYNAMIC = 1, REALLOCATE_CPU_STATIC = 2, REALLOCATE_ACK = 3};
enum {NORMAL, REALLOCATING};


struct scheduler {
  int algo;
  int priority;
  int boot_cpu_num;
  int curr_cpu_num;
  unsigned long cpus;
  
  // 滑动窗口相关变量
  int window_size;              // 窗口大小
  int *window_results;          // 窗口结果数组 (0:正常, 1:upset, 2:good)
  int window_index;             // 当前写入位置
  int total_upset_count;        // 窗口内总upset计数
  int total_good_count;         // 窗口内总good计数
  bool window_filled;           // 窗口是否已填满
  double ipc_upper_bound;
  double ipc_lower_bound;
  double upset_threshold_ratio;    // upset比例阈值（百分比）
  double good_threshold_ratio;     // good比例阈值（百分比）
  bool enable_rebalance;
  int status;
  int min_cpu_num;
  int max_cpu_num;
  volatile vcpu_count;
  spinlock_t lock;
  volatile void* vcpus;
  struct scheduler_done* done;
};


 union scheduler_msg_data {
  struct {
      uint8_t vm_id;
      uint8_t vcpu_id;

      //replay cpu_id
      uint8_t cpu_id;
  };
  uint64_t raw;
};

extern unsigned long static_start_time;
extern unsigned long linux_start_time;

 void schedulers_init();
 void scheduler_alloc();
 struct scheduler* get_priority_scheduler(int priority);
 void send_reallocate_msg_dynamic(struct scheduler* curr_scheduler, struct scheduler* target_scheduler);
 #endif /* __SCHEDULER_H__ */
 