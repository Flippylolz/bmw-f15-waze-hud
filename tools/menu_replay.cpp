// Offline EngineCodes transcript check. Only bounded stdin and aggregate output.
#include "f15_host.h"
#include <csignal>
#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace {
constexpr unsigned PerPage=4;
struct Source {
  f15_report report{};
  uint32_t quality=0;
  unsigned reads=0;
};
struct Expected {
  const char *scope,*header;
  uint32_t state;
};

uint32_t readReport(void *context,f15_report *out) {
  Source& source=*static_cast<Source*>(context);
  *out=source.report; // retain the imported flag and original scope
  out->session=1;
  out->revision=++source.reads;
  return source.quality;
}

// Independent expectations for the status byte in the exported text.
const char *label(uint32_t status) {
  if (status&1) return "Active";
  if (status&4) return "Pending";
  if (status&8) return "Stored";
  return "Unknown";
}

struct Field {
  unsigned model;
  const char *expected;
  unsigned matches;
};
struct Frame {
  Field fields[1+2*PerPage]{};
  unsigned updates=0;
};

void compare(void *context,uint32_t model,const char *text) {
  Frame& frame=*static_cast<Frame*>(context);
  ++frame.updates;
  for (auto& field:frame.fields)
    if (model==field.model) field.matches+=std::strcmp(text,field.expected)==0;
}

bool render(f15_host& host,const f15_report& report,unsigned page,const char *header) {
  Frame frame;
  char labels[PerPage][24]{};
  frame.fields[0]={80,header,0};
  for (unsigned i=0;i<PerPage;++i) {
    const unsigned row=page*PerPage+i;
    const char *detail="";
    if (row<report.count) {
      const auto& fault=report.rows[row];
      std::snprintf(labels[i],sizeof labels[i],"%.6s %s",fault.code,label(fault.status));
      detail=fault.description;
    }
    frame.fields[1+i]={81+i,labels[i],0};
    frame.fields[1+PerPage+i]={91+i,detail,0};
  }
  bool ok=f15_host_render(&host,&frame,compare)==1;
  ok &= frame.updates==1+2*PerPage;
  for (const auto& field:frame.fields) ok &= field.matches==1;
  return ok;
}

bool replay(Source& src,Expected& expected,unsigned& pages) {
  if (src.quality==F15_REPORT_FAILED) return false;
  expected=src.quality==F15_REPORT_PARTIAL ? Expected{"partial","Partial report",F15_ENGINE_PARTIAL}
           : src.report.count ? Expected{"complete","Engine codes found",F15_ENGINE_READY}
                              : Expected{"empty","No engine codes reported",F15_ENGINE_EMPTY};
  pages=(src.report.count+PerPage-1)/PerPage;
  if (!pages) pages=1; // verify the blank screen too

  f15_host host=F15_HOST_INIT;
  f15_config config=f15_config_init();
  config.access=F15_READ_ENGINE;
  config.context=&src;
  config.read_engine=readReport;
  // Check every step, including teardown. No vehicle provider or persistence.
  bool ok=f15_host_open(&host,&config)==1;
  ok &= f15_host_action(&host,F15_ENGINE_CODES,0,10,0,0)==1;
  ok &= src.reads==0;
  ok &= f15_host_action(&host,F15_ENGINE_CODES,101,23,1,0)==1;
  const unsigned visits=pages+(pages>1);
  for (unsigned i=0;i<visits;++i) {
    if (i) ok &= f15_host_action(&host,F15_ENGINE_CODES,101,29,i+1,0)==1;
    const unsigned page=i%pages;
    f15_status v{};
    ok &= f15_host_view(&host,&v)==1;
    ok &= v.app==F15_ENGINE_CODES;
    ok &= v.state==101;
    ok &= v.page==page;
    ok &= v.engine_status==expected.state;
    ok &= v.count==src.report.count;
    ok &= v.quality==src.quality;
    ok &= v.imported==1;
    ok &= !(v.can_clear|v.can_control|v.clear_ticket|v.control_ticket);
    ok &= !f15_host_enabled(&host,F15_ENGINE_CODES,101,25);
    ok &= f15_host_enabled(&host,F15_ENGINE_CODES,101,29)==int(pages>1);
    ok &= render(host,src.report,page,expected.header);
  }
  ok &= src.reads==1;
  ok &= f15_host_close(&host)==1;
  return ok;
}
} // namespace

int main(int argc,char**) {
  std::signal(SIGPIPE,SIG_IGN);
  if (argc!=1 || isatty(STDIN_FILENO)) {
    std::fputs("Redirect one EngineCodes report to standard input. No arguments.\n",stderr);
    return 2;
  }
  char input[8192+1];
  const size_t size=std::fread(input,1,sizeof input,stdin);
  if (std::ferror(stdin) || size==sizeof input) {
    std::fputs("Unreadable input or report exceeds 8192 bytes.\n",stderr);
    return 2;
  }
  Source source;
  source.quality=f15_decode_deck(input,size,&source.report);
  Expected expected{};
  unsigned pages=0;
  if (replay(source,expected,pages)) {
    std::printf("menu=verified source=imported scope=%s rows=%u pages=%u wrap=%s reads=%u\n",
                expected.scope,unsigned(source.report.count),pages,pages>1 ? "verified":"disabled",source.reads);
    std::fflush(stdout);
    if (!std::ferror(stdout)) return 0;
  }
  if (source.quality==F15_REPORT_FAILED) {
    std::fputs("Invalid EngineCodes report.\n",stderr);
    return 2;
  }
  std::fputs("Menu verification or output failed.\n",stderr);
  return 1;
}
