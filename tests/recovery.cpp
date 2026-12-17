// Real POSIX sink in a private working directory. Exercise both programmatic
// failures and failure to save, with no route, provider or car connection.
#include "f15_host.h"
#include "f15_recovery_file.h"
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace {
const char dir[] = ".f15-recovery";
const char file[] = ".f15-recovery/last-incident.json";
const char marker[] = "PRIVATE_PAYLOAD_MUST_NOT_LEAK";
std::string readback() {
  struct stat s{};
  assert(!lstat(file,&s) && S_ISREG(s.st_mode) && (s.st_mode&0777)==0600);
  assert(s.st_size>0 && s.st_size<320);
  FILE *fp=std::fopen(file,"rb");
  assert(fp);
  char data[320]{};
  assert(std::fread(data,1,sizeof data,fp)==size_t(s.st_size));
  assert(!std::fclose(fp));
  std::string text(data);
  assert(text.find(marker)==std::string::npos);
  assert(text.find("{\"schema\":1,\"build\":\"" F15_BUILD_ID "\",\"unix_seconds\":")==0);
  assert(text.size()==size_t(s.st_size) && text.back()=='\n');
  return text;
}
int throwing(void*,const f15_incident*) { throw marker; }
int not_saved(void*,const f15_incident*) { return 2; }
uint32_t crash(void*,f15_report* out) {
  std::strcpy(out->rows[0].description,marker);
  throw marker;
}
void touch(const std::string& path) {
  int fd=open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);
  assert(fd>=0 && close(fd)==0);
}
} // namespace

int main() {
  int cwd=open(".",O_RDONLY|O_DIRECTORY);
  char test[]="recovery-XXXXXX";
  assert(cwd>=0 && mkdtemp(test) && !chdir(test));
  const mode_t prior=umask(0);
  f15_incident e{F15_INCIDENT_ABI,F15_AREA_CARPLAY,F15_STAGE_DISPLAY,F15_REASON_EXCEPTION,420};
  const f15_rescue desktop=f15_desktop_rescue();
  assert(!f15_rescue_save({},&e));
  assert(!f15_rescue_save(desktop,nullptr));
  assert(!f15_rescue_save({nullptr,throwing},&e));
  assert(!f15_rescue_save({nullptr,not_saved},&e));
  assert(!f15_rescue_file(nullptr,nullptr));
  for (auto bound : {0u,UINT32_MAX}) {
    auto probe=e;
    probe.version=bound;
    assert(!f15_rescue_save(desktop,&probe));
    probe=e; probe.area=bound;
    assert(!f15_rescue_save(desktop,&probe));
    probe=e; probe.stage=bound;
    assert(!f15_rescue_save(desktop,&probe));
    probe=e; probe.reason=bound;
    assert(!f15_rescue_save(desktop,&probe));
  }
  assert(access(dir,F_OK)!=0);
  char missing[]="missing", real_dir[]=".";
  assert(!f15_rescue_file(missing,&e));
  assert(!symlink(".",dir) && !f15_rescue_save(desktop,&e) && !unlink(dir));
  assert(!mkdir(dir,0755) && !f15_rescue_save(desktop,&e) && !rmdir(dir));
  errno=EAGAIN;
  assert(f15_rescue_save(desktop,&e)==1 && errno==EAGAIN);
  struct stat s{};
  assert(!stat(dir,&s) && (s.st_mode&0777)==0700);
  std::string first=readback();
  assert(first.find("\"area\":\"carplay\",\"stage\":\"display\",\"reason\":\"exception\",\"tick_ms\":\"420\"}")!=std::string::npos);
  assert(!chmod(file,0644));
  assert(!f15_rescue_file(real_dir,&e));
  assert(!chmod(file,0600));
  assert(!link(file,"sibling") && !f15_rescue_save(desktop,&e));
  assert(!unlink("sibling") && readback()==first);
  assert(!rename(file,"original") && !symlink("../original",file));
  assert(!f15_rescue_save(desktop,&e));
  assert(!unlink(file) && !rename("original",file) && readback()==first);
  std::string temp=std::string(dir)+"/.pending-"+std::to_string(getpid())+"-";
  for (int i=0;i<4;i++) touch(temp+std::to_string(i));
  e={F15_INCIDENT_ABI,F15_AREA_REPLAY,F15_STAGE_OUTPUT,F15_REASON_TIMEOUT,UINT64_MAX};
  assert(!f15_rescue_save(desktop,&e) && readback()==first);
  assert(!unlink((temp+"3").c_str()));
  assert(f15_rescue_file(real_dir,&e));
  for (int i=0;i<3;i++) assert(!unlink((temp+std::to_string(i)).c_str()));
  assert(readback().find("\"tick_ms\":\"18446744073709551615\"")!=std::string::npos);

  // The host catches a thrown engine-provider error, invalidates the handle
  // and saves only the stage. There must be no second delivery or stale report.
  f15_host h=F15_HOST_INIT;
  f15_config cfg=f15_config_init();
  cfg.access=F15_READ_ENGINE;
  cfg.read_engine=crash;
  cfg.rescue=desktop;
  assert(f15_host_open(&h,&cfg));
  assert(f15_host_action(&h,F15_ENGINE_CODES,0,10,100,0));
  assert(!f15_host_action(&h,F15_ENGINE_CODES,101,23,200,0));
  f15_incident incident{};
  uint32_t saved=0;
  assert(f15_host_incident(&h,&incident,&saved) && saved==1);
  assert(incident.area==F15_AREA_IDRIVE && incident.stage==F15_STAGE_READ_ENGINE);
  auto last=readback();
  assert(last.find("\"area\":\"idrive\",\"stage\":\"read-engine\",\"reason\":\"exception\"")!=std::string::npos);
  assert(!f15_host_action(&h,F15_ENGINE_CODES,101,23,300,0));
  assert(f15_host_close(&h) && last==readback());
  assert(!unlink(file) && !rmdir(dir));
  umask(prior);
  assert(!fchdir(cwd) && !close(cwd) && !rmdir(test));
  std::puts("Redacted incident saved. Verified privacy, file permissions, atomic replacement and quarantined host.");
}
