#include <linux/sched.h>
#include <linux/d_params.h>

#define RED     "\033[0;31m"
#define GREEN   "\033[0;32m"
#define YELLOW  "\033[0;33m"
#define BLUE    "\033[0;34m"
#define RESET   "\033[0m"

static void enqueue_task_LTF(struct rq *rq, struct task_struct *p, int flags){
	struct LTF_rq *LTF_rq;
	struct LTF_entity *listentry;
	struct d_params *dparams;
	
	
	LTF_rq = &rq->ltf;
	LTF_rq->task_count++;
	
	//dparams = &p->dparams;

	listentry = &p->LTF_entity;
	listentry->time = 1;
	listentry->proc = p;
	
	list_add_tail(&listentry->entity, &LTF_rq->tasks);
	//struct hy345_entity *added = list_first_entry(&hy345_rq->tasks, struct hy345_entity, entity);

	printk("%s[ENQUEUE]%s pid:%i\n",GREEN,RESET,p->pid);
}

//Function to mark tasks to be killed
static void kill_task_LTF(struct rq *rq){

	struct LTF_rq *LTF_rq;
	struct LTF_entity *LTF_entity;
	int i = 0;

	LTF_rq = &rq->ltf;
	
	list_for_each_entry(LTF_entity,&LTF_rq->tasks, entity) {
		
		if (LTF_entity && LTF_entity->proc) {
			if(LTF_entity->should_be_killed){
				printk("Should kill proc: %i\n",LTF_entity->proc->pid);
				//Send a SIGKILL, need to run the task in order for it to be killed. Tasks to be killed will be selected after all tasks that
				//are within their deadline end or become late.
				send_sig(SIGKILL, LTF_entity->proc, 1);
				i++;
				LTF_entity->should_be_killed = 0;
				LTF_entity->dead_task_running = 1;
			}
		}
	}
	if(!i)rq->ltf.to_be_killed_present = 0;
}

static void dequeue_task_LTF(struct rq *rq, struct task_struct *p, int flags){

	struct LTF_rq *LTF_rq;
	struct LTF_entity *LTF_entity;

	long long sched_time_ms = sched_clock(); //scheduler clock in ns

	sched_time_ms = div64_s64(sched_time_ms,NSEC_PER_MSEC);
	LTF_rq = &rq->ltf;
	LTF_rq->task_count--;
	LTF_entity = &p->LTF_entity;

	if(LTF_rq->fastSwitchTask == p)LTF_rq->fastSwitchTask = NULL;
	printk("%s[DEQUEUE]%s pid:%i run for:%ld\n",RED,RESET,p->pid,sched_time_ms - (long long)p->LTF_entity.start_time_ms);
	list_del(&LTF_entity->entity);
}

static void set_tasks_t_value(struct rq *rq, struct list_head *tasks, int flag){

	struct LTF_entity *LTF_entity;
	struct task_struct *selected = NULL;
	struct task_struct *fallback = NULL;
	int min_time = INT_MAX, min_time_fallback = INT_MAX;
	long long sched_time_ms = sched_clock(); //scheduler clock in ns

	sched_time_ms = div64_s64(sched_time_ms,NSEC_PER_MSEC);

	//iterate through the runqueue
	list_for_each_entry(LTF_entity,tasks, entity) {

		if (LTF_entity && LTF_entity->proc) {

			int t = 0, params_set = 0;
			long long A=0, B=0;

			//computing based on our policy
			if(LTF_entity->proc->dparams.deadline != 0 ){
				A = (LTF_entity->start_time_ms + (LTF_entity->proc->dparams.deadline * MSEC_PER_SEC) - sched_time_ms);
				B = LTF_entity->proc->dparams.est_runtime;
				if(B == 0) B = 1;
				params_set = 1;
			}
			
			if(B != 0) t = div64_s64(A,B);
			LTF_entity->t_value = t;
			LTF_entity->temp_time = sched_time_ms;
			if(flag)
				printk("%s[SET TASK T VALUES]%s pid:%i times proc run on cpu:%i  start time:%ldms  t:%i A:%lld B:%lld\n",RED,RESET,LTF_entity->proc->pid,LTF_entity->time,LTF_entity->start_time_ms,t,A,B);
			
			if(params_set && ( t <= 0 || A - B <= 0) && !LTF_entity->dead_task_running){ //if the task is past its deadline or it wont end in time, mark to end it
				//printk("KILL %i\n",LTF_entity->proc->pid);
				LTF_entity->should_be_killed = 1;
				rq->ltf.to_be_killed_present = true;
				
			}

			if (t < min_time  && t >= 0) {
				min_time = t;
				selected = LTF_entity->proc;
			}
			//if there are no tasks within their deadline, select a late process to be killed
			if((t < min_time || t < min_time_fallback ) && t < 0){
				fallback = LTF_entity->proc;
				min_time_fallback = t;
			}
		}
	}
	rq->ltf.fastSwitchTask = selected;

	//select task to be killed
	if(selected == NULL){
		rq->ltf.fastSwitchTask = fallback;
		if(fallback->LTF_entity.should_be_killed)resched_task(rq->curr);
	} 
	
}

static struct task_struct *pick_next_task_LTF(struct rq *rq){
	struct task_struct *selected = NULL;
	struct LTF_rq *LTF_rq;
	

	LTF_rq = &rq->ltf;

	if(LTF_rq->task_count == 0)
		return NULL;

	if(LTF_rq->fastSwitchTask == NULL)set_tasks_t_value(rq,&LTF_rq->tasks,0);
	
	selected = LTF_rq->fastSwitchTask;

	if(selected)
		printk("[PICK] new picked %i %i %i\n",selected->pid , selected->dparams.deadline, selected->dparams.est_runtime);
	return selected;

}

static void switched_to_LTF(struct rq *rq, struct task_struct *p,int running){
	printk("[SWITCH]\n");
	
	if (running)
		resched_task(rq->curr);
	return;
}

static void task_tick_LTF(struct rq *rq, struct task_struct *p, int queued){
	//printk("tick %i\n",p->pid);
	struct LTF_rq *LTF_rq;
	struct LTF_entity *LTF_entity;
	struct d_params *dparams;
	
	LTF_rq = &rq->ltf;
	LTF_entity = &p->LTF_entity;
	dparams = &p->dparams;
	
	long long sched_time_ms = sched_clock(); //scheduler clock in ns
	sched_time_ms = div64_s64(sched_time_ms,NSEC_PER_MSEC);

	if(p){

		if(LTF_entity->time)LTF_entity->time++;

		if(dparams->deadline != 0){

			dparams->est_runtime = dparams->est_runtime - (sched_time_ms - LTF_entity->temp_time);
			if(dparams->est_runtime <= 0)
				dparams->est_runtime = 0;
		}
		
	}
	

	set_tasks_t_value(rq,&LTF_rq->tasks,1);

	if(LTF_rq->fastSwitchTask == p){
		printk("[TICK] no resched needed\n");
		return;
	}
	
	printk("[TICK] Resched needed\n");
	resched_task(rq->curr);
	return;
}

static void put_prev_task_LTF(){
	
	return;
}

static void yield_task_LTF(){
	
	return;
}

static void check_preempt_curr_LTF(struct rq *rq, struct task_struct *p, int flags){

	if (rq->curr == p)
    	return;

	if(p->policy == rq->curr->policy){
		printk("[PREEMPT] check for pid:%i\n",p->pid);

		set_tasks_t_value(rq,&rq->ltf.tasks,0);

		if(rq->ltf.fastSwitchTask == p){
			printk("[PREEMPT] preempt needed\n");
			resched_task(rq->curr);
		}
	}
	return;
}


static int select_task_rq_LTF(struct rq *rq, struct task_struct *p, int sd_flag, int wake_flags){ //pick the cpu to run on
	//better than nothing, works
	return select_task_rq_fair(rq,p,sd_flag,wake_flags);
}


static void set_curr_task_LTF(struct rq *rq){
	
}

static const struct sched_class deadline_LTF_sched_class = {
	.next			= &rt_sched_class,
	.enqueue_task		= enqueue_task_LTF,
	.dequeue_task		= dequeue_task_LTF,
	.yield_task		= yield_task_LTF,

	.check_preempt_curr	= check_preempt_curr_LTF,
	
	.select_task_rq	 =   select_task_rq_LTF,
	.pick_next_task		= pick_next_task_LTF,
	.put_prev_task		= put_prev_task_LTF,

	.task_tick		= task_tick_LTF,
	

	.switched_to		= switched_to_LTF,

	.set_curr_task          = set_curr_task_LTF
	
};

//taskset 0x2 ./a.out &
/*taskset 0x1
c167ec20
c167ec80
c167eda0
c167ece0
c167ed40
*/

