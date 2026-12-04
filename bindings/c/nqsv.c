/* SPDX-License-Identifier: Apache-2.0 */
#include "nqsv.h"
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
static int call(const char *compiler, char *const args[]) {
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) { execvp(compiler,args); _exit(127); }
    int status; pid_t result;
    do { result=waitpid(pid,&status,0); } while(result<0 && errno==EINTR);
    return result<0 || !WIFEXITED(status) ? -1 : WEXITSTATUS(status);
}
int nqsv_validate_file(const char *compiler,const char *path) {
    char *const args[]={(char*)compiler,"nqsv-check",(char*)path,0}; return call(compiler,args);
}
int nqsv_convert_file(const char *compiler,const char *from,const char *to,const char *input,const char *output) {
    char *const args[]={(char*)compiler,"nqsv-convert",(char*)from,(char*)to,(char*)input,(char*)output,0}; return call(compiler,args);
}
