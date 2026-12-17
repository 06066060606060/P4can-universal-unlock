"""Exercise real language persistence, HTTP validation and gzip selection on host."""
from pathlib import Path
import os, subprocess, tempfile
ROOT=Path(__file__).resolve().parents[1]
web=(ROOT/'web_api.h').read_text()
a=web.index('static void httpRoot() {');root_fn=web[a:web.index('\n}',a)+2]
code=r'''#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <map>
using String=std::string;
static bool present=false,writeOk=true,openOk=true,verifyOk=true;
static uint8_t stored=0;
struct Preferences {
 bool begin(const char* ns,bool){assert(std::string(ns)=="features");return openOk;}
 uint8_t getUChar(const char*k,uint8_t d){assert(std::string(k)=="uiLanguage");return present&&verifyOk?stored:d;}
 size_t putUChar(const char*k,uint8_t v){assert(std::string(k)=="uiLanguage");if(!writeOk)return 0;present=true;stored=v;return 1;}
 void end(){}
};
struct Server {
 std::map<std::string,String> args,headers;int status=0;String body;const char* payload=nullptr;size_t length=0;
 bool hasArg(const char*k){return args.count(k);}
 String arg(const char*k){return args[k];}
 void send(int s,const char*,const String&b){status=s;body=b;}
 void sendHeader(const char*k,const char*v){headers[k]=v;}
 void send_P(int s,const char*,const char*p,size_t n){status=s;payload=p;length=n;}
}server;
struct JsonWriterArduino{
 String &s;explicit JsonWriterArduino(String&out):s(out){}
 void boolean(const char*,bool){}
 void string(const char*,const char*v){s=v;}
 void finish(){}
};
static const uint8_t INDEX_HTML_EN_GZ[]={1,2},INDEX_HTML_ZH_GZ[]={3,4,5},INDEX_HTML_TW_GZ[]={6,7,8,9};
static const size_t INDEX_HTML_EN_GZ_LEN=2,INDEX_HTML_ZH_GZ_LEN=3,INDEX_HTML_TW_GZ_LEN=4;
#include "dashboard_language.h"
'''+root_fn+r'''
int main(){
 dashboardLanguageLoad();assert(dashboardLanguage==0&&std::string(dashboardLanguageCode())=="en");
 httpRoot();assert(server.status==200&&server.payload==(const char*)INDEX_HTML_EN_GZ&&server.length==2&&server.headers["Content-Encoding"]=="gzip"&&server.headers["Content-Language"]=="en"&&server.headers["Cache-Control"]=="no-store");
 httpDashboardLanguageStats();assert(server.status==200&&server.body=="en");
 httpDashboardLanguageUpdate();assert(server.status==400&&!present);
 for(const char*v:{"","zh","fr","EN","1"}){server.args={{"language",v}};httpDashboardLanguageUpdate();assert(server.status==400&&!present);}
 server.args={{"language","zh-CN"}};httpDashboardLanguageUpdate();assert(server.status==200&&stored==1&&dashboardLanguage==1&&server.body=="zh-CN");
 dashboardLanguage=0;dashboardLanguageLoad();assert(dashboardLanguage==1);httpRoot();assert(server.payload==(const char*)INDEX_HTML_ZH_GZ&&server.length==3&&server.headers["Content-Language"]=="zh-CN");
 server.args["language"]="zh-TW";httpDashboardLanguageUpdate();assert(server.status==200&&stored==2&&dashboardLanguage==2&&server.body=="zh-TW");
 dashboardLanguage=0;dashboardLanguageLoad();assert(dashboardLanguage==2);httpRoot();assert(server.payload==(const char*)INDEX_HTML_TW_GZ&&server.length==4&&server.headers["Content-Language"]=="zh-TW");
 assert(dashboardLanguageSave(1));
 writeOk=false;server.args["language"]="en";httpDashboardLanguageUpdate();assert(server.status==503&&dashboardLanguage==1);writeOk=true;
 verifyOk=false;assert(!dashboardLanguageSave(0)&&dashboardLanguage==1);verifyOk=true;
 server.args["language"]="en";httpDashboardLanguageUpdate();assert(server.status==200&&dashboardLanguage==0&&stored==0);
 stored=255;dashboardLanguageLoad();assert(dashboardLanguage==0);openOk=false;assert(!dashboardLanguageSave(1));dashboardLanguageLoad();assert(dashboardLanguage==0);
 assert(!dashboardLanguageSave(3));
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'language.cpp').write_text(code)
 subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-I',str(ROOT),str(p/'language.cpp'),'-o',str(p/'language')],check=True)
 subprocess.run([str(p/'language')],check=True)
print('PASS: real language defaults, NVS restore/failures, strict API and EN/zh-CN/zh-TW root selection')
