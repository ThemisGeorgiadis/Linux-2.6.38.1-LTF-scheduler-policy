#include <linux/kernel.h>
#include <linux/sched.h>
#include <linux/uaccess.h>
#include <linux/d_params.h>
#include <linux/time.h>
#include <linux/math64.h>
#include <asm-generic/errno-base.h>

asmlinkage long sys_set_proc_info(int deadline, int est_runtime){
    long long nstime = sched_clock(); //scheduler clock in ns
    long long mstime = div64_s64(nstime,NSEC_PER_MSEC);
    if(deadline<=0 || est_runtime <0){
        printk("sys_set_proc_info Failed\n");
        return EINVAL;
    } 
    //printk("%lld %lld\n",mstime+est_runtime , mstime+deadline*MSEC_PER_SEC);
    if(mstime + est_runtime > mstime + deadline*MSEC_PER_SEC ){
        printk("sys_set_proc_info FAILED\n");
        return EINVAL;
    } 
    struct task_struct *tskStr = get_current();
    task_lock(tskStr);
    tskStr->dparams.deadline = deadline;
    tskStr->dparams.est_runtime = est_runtime;
    tskStr->LTF_entity.start_time_ms = mstime;
    tskStr->LTF_entity.t_value = 0;
    tskStr->LTF_entity.should_be_killed = 0;
    tskStr->LTF_entity.dead_task_running = 0;
    task_unlock(tskStr);
    printk("sys_set_proc_info %i %i success\n",tskStr->dparams.deadline,tskStr->dparams.est_runtime);
    return 0;
}

asmlinkage long sys_get_proc_info(struct d_params *params){
    if(!access_ok(VERIFY_WRITE , (void *)params, sizeof(void*)) || !params){
        printk("sys_get_proc_info FAILED\n");
        return EINVAL;
    }
    struct task_struct *tskStr = get_current();
    struct d_params p_params;
    task_lock(tskStr);
    p_params.deadline = tskStr->dparams.deadline;
    p_params.est_runtime = tskStr->dparams.est_runtime;
    task_unlock(tskStr);
    copy_to_user(params, &p_params , sizeof(struct d_params));
    printk("sys_get_proc_info success\n");
    return 0;
}