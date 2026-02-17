#include<fcntl.h>
#include<signal.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<sys/wait.h>
#include<unistd.h>
#define STRING_SIZE 32
//#define COMMAND_SIZE 8
#define WORDS_COUNT 5

size_t sig_count = 9;//can be increased 
const char* signals[] = { "-SIGHUP", "-SIGINT","-SIGQUIT","-SIGILL","-SIGTRAP","-SIGABRT","-SIGBUS", "-SIGFPE", "SIGKILL" };
typedef struct process {
    pid_t pid;
    char** cmd;
    int status;// результат команды, 0 - корректно, 1 - ошибка//for &&  and ||
    int in, out, error;// in > (1), >> (2), out < (1), error (|&)
    char* infile_name;
    char* outfile_name;
    int state;// 1 - exited  2 - signaled  3 - continued  4 - stopped
    struct process* next;
} process;

typedef struct jobs {
    process* first;
    process* last;
    pid_t pgid;
    char* full_name;//job full name, eg (ls | wc &)
    int index;//index of job
    int status;//1 - exited  2 - signaled  3 - continued  4 - stopped
    int state; //bg or fg
    int res;// ||(1), &&(0), ;(4), &(2)//flag_how  
    struct jobs* next;
} jobs;
//cmd_members and enders for push_back func only

const char* convey_enders[] = { "&&", ";", "||", "&" };//1 2 3 4
size_t cmd_flags_size = 7;
const char* conv_members[] = { "|", "|&", "<", ">", ">>", ">&", ">>&" };


int DefineRes(char* word) {//result flag
    if (strcmp(word, "&&") == 0) {
        return 0;
    }if (strcmp(word, "||") == 0) {
        return 1;
    }
    else if (strcmp(word, "&") == 0) {
        return 2;
    }
    else if (strcmp(word, ";") == 0) {
        return 4;
    }
    return 3;//we faced anything but not convey_ender
    //i can do this func other way
    //������� ������ &&
}
void print_words(char** words) {
    int i = 0;
    while (words[i] != NULL) {
        printf("%s ", words[i]);
        i++;
    }
    printf("\n");
}
char* get_name(char** words, int start_wi, int end_wi) {
    char* res = calloc(256, sizeof(char));
    int symbol_i = 0, res_i = 0;
    while (start_wi <= end_wi) {
        while (words[start_wi][symbol_i] != '\0') {
            res[res_i++] = words[start_wi][symbol_i++];
        }
        //word is ended
        res[res_i++] = ' ';
        symbol_i = 0;
        start_wi++;
    }
    res[res_i] = '\0';
    return res;
}
process* make_process(char** words, int* windex) {
    int r_count = 0, w_count = 0;
    process* temp = calloc(1, sizeof(process));
    int max_cmd_size = 0;
    int chg_flag = 0;//change flag - smth has changed
    temp->cmd = calloc(max_cmd_size + 1, sizeof(process));
    while (words[*windex] != NULL) {
        chg_flag = 0;
        if (DefineRes(words[*windex]) != 3) {//met convey_ender
            //temp->cmd[max_cmd_size] = NULL;
            break;
        }
        for (int i = 0; i < cmd_flags_size; i++) {//not convey_ender
            if (strcmp(words[*windex], conv_members[i]) == 0) {
                if (i == 0) {// |
                    temp->cmd[max_cmd_size] = NULL;
                    (*windex)++;
                    return temp;
                }
                else if (i == 1) {// |&
                    temp->cmd[max_cmd_size] = NULL;
                    (*windex)++;
                    temp->error = -1;
                    return temp;
                }
                else if (i == 2) {// <
                    
                    r_count++;
                    if (r_count > 1) {
                        int rd = open(temp->outfile_name, O_RDONLY);
                        close(rd);
                        r_count = 1;
                    }
                    (*windex)++;
                    temp->out = 1;
                    temp->outfile_name = words[*windex];
                    (*windex)++;
                    chg_flag = 1;
                    break;
                }
                else if (i == 3) {// >
                    w_count++;
             
                    if (w_count > 1) {
                        int wd = open(temp->infile_name, O_WRONLY | O_CREAT | O_TRUNC, 0664);
                        close(wd);
                        w_count = 1;
                    }
                    
                    (*windex)++;
                    temp->in = 1;
                    temp->infile_name = words[*windex];
                    (*windex)++;
                    chg_flag = 1;
                    break;
                }
                else if (i == 4) {// >>
                    w_count++;
                    
                    if (w_count > 1) {
                        int wd = open(temp->infile_name, O_WRONLY | O_CREAT | O_APPEND, 0664);
                        close(wd);
                        w_count = 1;
                    }
                    (*windex)++;
                    temp->in = 2;
                    temp->infile_name = words[*windex];
                    (*windex)++;
                    chg_flag = 1;
                    break;
                }
                else if (i == 5) {// >&
                    w_count++;
                    if (w_count > 1) {
                        int wd = open(temp->infile_name, O_WRONLY | O_CREAT | O_TRUNC, 0664);
                        close(wd);
                        w_count = 1;
                    }
                    (*windex)++;
                    temp->in = 1;
                    temp->error = 1;//perhabs i remove this
                    temp->infile_name = words[*windex];
                    (*windex)++;
                    chg_flag = 1;
                    break;

                }
                else if (i == 6) {// >>&
                    w_count++;
                    
                    if (w_count > 1) {
                        int wd = open(temp->infile_name, O_WRONLY | O_CREAT | O_APPEND, 0664);
                        close(wd);
                        w_count = 1;
                    }
                    (*windex)++;
                    temp->in = 2;
                    temp->error = 1;
                    temp->infile_name = words[*windex];
                    (*windex)++;
                    break;
                }
            }
        }
        //add a word if nothing has changed
        if (chg_flag == 0) {
            temp->cmd[max_cmd_size] = words[*windex];
            max_cmd_size++;
            temp->cmd = realloc(temp->cmd, (max_cmd_size + 1) * sizeof(char*));
            (*windex)++;
        }
    }
    temp->cmd = realloc(temp->cmd, (max_cmd_size) * sizeof(char*));
    max_cmd_size++;
    temp->cmd[max_cmd_size] = NULL;
    temp->next = NULL;//i may remove it
    return temp;
}
void push_process(jobs* j_node, char** words, int* windex) {
    if (j_node->first == NULL) {
        j_node->first = make_process(words, windex);
        j_node->last = j_node->first;
    }
    else {
        j_node->last->next = make_process(words, windex);
        j_node->last = j_node->last->next;
    }
}
jobs* job_node(char** words, int* windex) {
    int start_wi = (*windex);
    jobs* j_node = calloc(1, sizeof(jobs));
    j_node->next = NULL;
    while (words[*windex] != NULL) {
        int res_flag = DefineRes(words[*windex]);
        if (res_flag != 3) {//this is flag !1488
            j_node->res = res_flag;
            j_node->state = 0;
            if (res_flag == 2) {//&
                j_node->state = 1;
            }
            (*windex)++;
            break;
        }
        push_process(j_node, words, windex);
    }
    int end_wi = 0;//0 by default
    end_wi = (*windex) - 1;
    j_node->full_name = get_name(words, start_wi, end_wi);
}

jobs* create_jobs(char** words) {
    //jobs* res = calloc(1, sizeof(jobs));
    jobs* res = NULL;
    int windex = 0;
    if (res == NULL) {
        res = job_node(words, &windex);
    }
    jobs* cur = res;
    while (words[windex] != NULL) {
        cur = cur->next;
        cur = job_node(words, &windex);
    }
    cur->next = NULL;
    return res;
}


void addjobs(jobs** JC, jobs* j) {
    if (*JC == NULL) {
        (*JC) = j;
    }
    else {
        jobs* q = (*JC);
        while (q->next != NULL) {
            q = q->next;
        }
        q->next = j;
    }
}
void update_status(jobs* j, pid_t pid, int status) {
    process* p = j->first;
    while (p != NULL) {
        if (p->pid == pid) {
            if (WIFEXITED(status) == 1) {
                p->state = 1;//если закончился
                p->status = WEXITSTATUS(status);
            }
            if (WIFCONTINUED(status) == 1) {
                p->state = 3;//если продолжился
            }
            if (WIFSIGNALED(status) == 1) {
                p->state = 2;//если убит сигналом
                p->status = 1;
            }
            if (WIFSTOPPED(status) == 1) {
                p->state = 4;//если был остановлен
                p->status = 1;
            }
            return;
        }
        p = p->next;
    }
int do_fg(jobs** JC) {
    tcsetpgrp(STDIN_FILENO, (*JC)->pgid);//получение доступа к терминалу, на передний план переносим группу процессов
    kill(-(*JC)->pgid, SIGCONT);//продолжаем
    int status;
    while (1) {
        pid_t pid = waitpit(-(*JC)->pgid, &status, ONETRACED);
        if (pid == -1) {
            break;
        }
        update_status((*JC), status, pid);
    }
    tcsetpgrp(STDIN_FILENO, getpid());//возвращаем доступ к терминалу родительскому процессу.
    return (*JC)->last->status;//зачем возвращать статус
}
int do_bg(jobs** JC) {
    kill((*JC)->pgid, SIGCONT);
    printf("[%d] %s\n", js->index, js->name);//разве мы не должны менять также переменную state?
    return 0;
}
int do_jobs(jobs** JC) {
    for (jobs* j = (*JC); j != NULL; j = j->next) {
        if (j->status == 1 || j->status == 2) {
            printf("[%d] %s finished\n", j->index, j->fullname);
        }
        if (j->status == 3) {
            printf("[%d] %s running\n", j->index, j->fullname);
        }
        if (j->status == 4) {
            printf("[%d] %s stopped\n", j->index, j->fullname);
        }
    }
    return 0;
}
int one_function(jobs** JC) {//j - mewJobs
    if (strcmp(j->first->cmd[0] == "fg") {
        return do_fg(JC);//last->status
    }
    else if (strcmp(j->first->cmd[0] == "bg") {
        return do_bg(JC);//0
    }
    else if (strcmp(j->first->cmd[0] == "jobs") {
        return do_jobs(JC);//0
    }
    return 5;
}
void execute3(jobs* JC, jobs* j, process* p) {
    if (j->status == 0) {//fg job
        tcsetpgrp(STDIN_FILENO, j->pgid);
    }
    signal(SIGINT, SIG_DFL);
    signal(SIGTTIN, SIG_DFL);
    signal(SIGTTOU, SIG_DFL);
    signal(SIGSTP, SIG_DFL);
    signal(SIGQUIT, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    execvp(p->cmd[0], p->cmd);
    perror("execvp");
    exit(1);
}
int execute2(jobs* j, jobs** JC) {// конвейер, фоновый
    int fd[2], outfile, infile = STDIN_FILENO;
    for (process* curr = j->first; curr != NULL; curr = curr->next) {
        if (curr->next != NULL) {//если еще не последний процесс,
            if (pipe(fd) == -1) {//то создаем pipe
                perror("pipe");
                return 1;
            }
            outfile = fd[1];//и перенаправляем поток записи в pipe
        }
        else {//иначе если последний процесс
            outfile = STDOUT_FILENO;//то печатаем в терминал
        }

        pid_t curr_pid = fork();
        if (curr_pid == -1) {
            perror("fork");
            return 1;
        }
        else if (curr_pid == 0) {
            setpgid(0, j->pgid);//отправляем процесс в группу с пидом j->pgid
            if (j->pgid == 0) {//только 1-й 
                j->pgid = getpid();
            }
            if (infile != STDIN_FILENO) {//читать из результата прошлой команды
                if (dup2(infile, STDIN_FILENO) == -1) {
                    perror("dup2");
                    return 1;
                }
                close(fd[0]);
            }
            if (outfile != STDOUT_FILENO) {// пока процесс не последний
                //то записывать будет в пайп
                if (dup2(fd[1], STDOUT_FILENO) == -1) {
                    perror("dup2");
                    return 1;
                }
                if (curr->error == 1) {//если нужно учитывать поток ошибок
                    if (dup2(fd[1], STDERR_FILENO) == -1) {
                        perror("dup2");
                        return 1;
                    }
                }
                close(fd[1]);
            }

            if (curr->in == 1) {
                int inFD = open(curr->infile_name, O_WRONLY | O_CREAT | O_TRUNC, 0664);
                if (inFD == -1) {
                    perror("open");
                    return 1;
                }
                if (dup2(inFD, STDOUT_FILENO) == -1) {
                    perror("dup2");
                    return 1;
                }
            }
            else if (curr->in == 2) {
                int inFD = open(curr->infile_name, O_WRONLY | O_CREAT | O_APPEND, 0664);
                if (inFD == -1) {
                    perror("open");
                    return 1;
                }
                if (dup2(inFD, STDOUT_FILENO) == -1) {
                    perror("dup2");
                    return 1;
                }
            }
            if (curr->out == 1) {
                int outFD = open(curr->outfile_name, O_RDONLY);
                if (outFD == -1) {
                    perror("open");
                    return 1;
                }
                if (dup2(outFD, STDIN_FILENO) == -1) {
                    perror("dup2");
                    return 1;
                }
            }
            execute3(*JC, j, curr);
        }
        if (j->pgid == 0) {
            j->pgid = curr_pid;//задаем группу процессов
        }
        setpgid(curr_pid, j->pgid);//помещаем дочерний процесс если он сам не поместился

        curr->state = 3;//продолжается
        curr->pid = curr_pid;

        if (infile != STDIN_FILENO) {
            close(infile);
        }
        if (outfile != STDOUT_FILENO) {
            close(outfile);
        }
        infile = fd[0];//для следующего процесса, чтобы он читал из пайпа
    }

    int status;//статус завершения процессов
    if (j->state == 0) {//в фоне  
        while (1) {
            pid_t pid = waitpid(-(j->pgid), &status, WUNTRACED);
            if (pid < 0 && errno == ECHILD) break;//нет дочерних процессову
            else if (pid < 0) {
                perror("waitpid: ");
                return 1;
            }
            update_status(j, pid, status);
            if (WIFSTOPPED(status) == 1) {//если остановлен
                addJob(JC, j);
                tcsetpgrp(STDIN_FILENO, getpid());// в передний план возвр текущий процесс
                putchar('\n');
                return 1;
            }
        }
        tcsetpgrp(STDIN_FILENO, getpid());
        int result = j->last->status;
        clean3(j->first);
        free(j->name);
        free(j);
        return result;
    }
    else {
        j->status = 3;//продолжаем
        addJob(JC, j);
    }
}
void execute1(jobs* newJobs, jobs** JC) {//jc, &j
    while (newJobs != NULL) {
        jobs* temp = newJobs->next;
        int prepare_result = newJobs->res;//how to do flag
        if (newJobs->state == 0 && newJobs->first->next == NULL) {//(state == 0) is no & state, no fg 1 &
            int inner = one_function(JC);//?

            if (inner != 5) {//внутрення команда
                if (inner == prepare_result || prepare_result == 2 || prepare_result == 4) {//only &&, ||, 
                    clean3(newJobs->first);
                    free(newJobs->full_name);
                    free(newJobs);
                    newJobs = temp;//no need in keeping previous temp, j
                    continue;
                }
                break;
            }
        }
        int result_of_job = execute2(newJobs, JC);
        if (result_of_job == prepare_result || prepare_result == 2 || prepare_result == 4) {
            newJobs = temp;
        }
        else {
            break;
        }

    }
}
int flag_appears(char* string, int pos) {//this foo only shows if special flag incoming
    if (string[pos] == ';' || string[pos] == '<' || string[pos] == '|' || string[pos] == '>' || string[pos] == '&')
        return 1;//special
    return 0;//not special
}
char* get_string() {
    int n = STRING_SIZE, i = 0;
    char* new_string = calloc(n, 1);//calloc initially fills all with 0, that's why no need to write explicitely '\0'
    char s;

    while ((s = getchar()) != '\n') {
        if (i >= n) {
            n *= 2;
            new_string = realloc(new_string, n);
        }
        if (s == '"' || s == 39) {
            char a = s;
            new_string[i] = s;
            i++;
            while ((s = getchar()) != a) {
                if (i >= n) {
                    n *= 2;
                    new_string = realloc(new_string, n);
                }
                new_string[i] = s;
                i++;
            }
        }
        new_string[i] = s;
        i++;
    }
    return new_string;
}
int empty_temp(char first_elem) {
    if (first_elem == '\0')//if empty
        return 1;
    return 0;//not empty
}
//a note: if you have an index, you can realloc in for (i+1)*sizeof(***) by*** i mean some type
char** split(char* string) {//plsss, use whitespaces
    int res_size = 0;//initially, it is 0, reflects the actual number of filled elems, like index for res
    int res_capacity = WORDS_COUNT;//in the end of the function i just resize the res, so that only used words left
    char** res = calloc(res_capacity, sizeof(char*));//result
    int tmp_capacity = STRING_SIZE;
    char* tmp = calloc(tmp_capacity, sizeof(char));//temporary word
    //int i = 0; i believe i don't need it, as  res_size is an actual index for res
    int j = 0, pos = 0, tmp_size = 0;//pos is index for a string, i and j for a res, k for a temp
    char special_flag;//' " whitespace , not sure if special chars should be considered here as well
    while (string[pos] == ' ' || string[pos] == '\t') { pos++; }//ignore all first whitespaces
    while (string[pos] != '\0') {
        if (tmp_size == tmp_capacity) {
            tmp_capacity += STRING_SIZE;
            tmp = realloc(tmp, tmp_capacity * sizeof(char));
        }
        if (res_size == res_capacity) {
            res_capacity += WORDS_COUNT;
            res = realloc(res, res_capacity * sizeof(char*));
        }
        if (string[pos] == ' ' || string[pos] == '\t') {
            //you have to finish current word
            while (string[pos] == ' ' || string[pos] == '\t') { pos++; }//ignore whitespaces
            //expressing temp to res[res_size]
            tmp[tmp_size] = '\0';//mby also i should consider the index after i used realloc, idk, mby for \0 or tmp_>
            res[res_size] = calloc(tmp_size + 1, sizeof(char));//+1 for \0, bc tmp_size starts with zero, not 1
            while (j <= tmp_size) {
                res[res_size][j] = tmp[j];//j because we need tmp from the beginning
                j++;
            }
            j = 0;
            res_size++;
            free(tmp);
            tmp_size = 0;
            tmp_capacity = STRING_SIZE;
            tmp = calloc(tmp_capacity, sizeof(char));
        }
        if (string[pos] == '"' || string[pos] == 39) {
            char a = string[pos];
            tmp[tmp_size++] = string[pos++];
            while (string[pos++] != a) { // if you not have Hu Tao
                if (tmp_size >= tmp_capacity) {
                    tmp_capacity += STRING_SIZE;
                    tmp = realloc(tmp, tmp_capacity * sizeof(char));
                }
                tmp[tmp_size++] = string[pos++];
            }
            tmp[tmp_size++] = a;
            //IF NEEDED, ADD ME HERE
        }
        //LET'S ASSUME, HE WON'T USE: sf sequence. Whitespaces required. s-symbol, f-flag
        if (flag_appears(string, pos)) {//i HOPE noone will try |||||| , linear combination with special symbols. WHAT IF INCORRECT FLAG WILL BE USED?
            char c = string[pos++];
            tmp[tmp_size++] = c;
            if (c == ';' || c == '<') {
                continue;//we do continue, bc these are the only 1 symbol special flag, not waiting anyth else
            }
            else if (c == '|') {
                if (string[pos] == '|') {
                    tmp[tmp_size++] = string[pos++];
                }
                else if (string[pos] == '&') {
                    tmp[tmp_size++] = string[pos++];
                }
                continue;
            }
            else if (c == '>') {
                if (string[pos] == '&') {
                    tmp[tmp_size++] = string[pos++];
                }
                else if (string[pos] == '>') {
                    tmp[tmp_size++] = string[pos++];
                    if (string[pos] == '&') {
                        tmp[tmp_size++] = string[pos++];
                    }
                }
                continue;
            }
            else if (c == '&') {
                tmp[tmp_size++] = string[pos++];
                if (string[pos] == '&') {
                    tmp[tmp_size++] = string[pos++];
                }
                continue;
            }
            //string[--pos] = ' ';//this should fix the problem with fs problem. sf is a bit harder to fix
        }
        //in some cases, if i went inside some if, i might wanna continue, not going throught the next string
        tmp[tmp_size++] = string[pos++];//next time tmp[tmp_size] is empty
    }//.whitespace and \t reaction
    if (string[pos - 1] != ' ' && string[pos - 1] != '\t') {
        tmp[tmp_size] = '\0';//mby also i should consider the index after i used realloc, idk, mb>
        res[res_size] = calloc(tmp_size + 1, sizeof(char));//+1 for \0, bc tmp_size starts with zer>
        while (j <= tmp_size) {
            res[res_size][j] = tmp[j];//j because we need tmp from the beginning
            j++;
        }
        res_size++;
        free(tmp);
        tmp_size = 0;
        tmp_capacity = STRING_SIZE;
        tmp = calloc(tmp_capacity, sizeof(char));
    }
    //.end:
    res_size++;//i am doing this only for res realloc, for resizing it, so that only used words left
    //and words index starts with zero, that is why i increment

    //res_capacity = res_size();
    res = realloc(res, res_size * sizeof(char*));//now res have only used sections, capacity = res_size
    res[res_size] = NULL;
    free(tmp);
    return res;
}
void free_words(char*** words) {
    int i = 0;
    while ((*words)[i] != NULL) {
        free((*words)[i]);
        i++;
    }
    free(*words);
}

int main() {
    signal(SIGINT, SIG_IGN);
    signal(SIGQUIT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
    jobs* jc = NULL;//
    while (1) {
        printf("askhat@askhat:$ ");
        char* string = get_string();

        if (strcmp(string, "exit") == 0) {
            //clean1(&j);
            free(string);
            break;
        }
        char** words = split(string);

        if (words[0] == "kill") {
            int sig_i = 0;
            while (sig_i < sig_count) {
                if (strcmp(words[1], signals[sig_i]) == 0) {
                    kill(sig_i + 1, atoi(words[2]));
                    break;
                }

            }
            printf("unknown signal\n");
            continue;
        }
        jobs* newjobs = create_jobs(words);
        print_words(words);
        //check(jc);
        free(string);
        free_words(&words);
        execute1(newjobs, &jc);
        //free(&j);//��� free(j);
    }
}