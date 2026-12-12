#!/usr/bin/env python3
"""Host test of the exact shell polling body, with a mocked device queue."""
import argparse
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser()
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)
source = (ROOT / 'kernel/desktop_shell.c').read_text()
body = source[source.index('static bool ce133_export_poll('):source.index('static void ce133_cmd(')]
(a.output / 'poll-body.inc').write_text(body)
(a.output / 'poll-test.c').write_text(r'''#include <assert.h>
#include <stdio.h>
#include <styleos/desktop_v0.h>
static int width=800,height=600,mx=400,my=300;
static bool mouse_down=true,ce133_capture=true;
static int clamp(int a,int l,int h){return a<l?l:a>h?h:a;}
static struct desk_event events[64];static unsigned pos,n;
bool desk_input_next(struct desk_event *e){if(pos==n)return false;*e=events[pos++];return true;}
#include "poll-body.inc"
int main(void){bool cancel=false;
 events[0]=(struct desk_event){.mouse=true,.dx=500,.dy=-500,.buttons=0};
 events[1]=(struct desk_event){.key=1,.modifiers=DESK_CTRL};
 events[2]=(struct desk_event){.key=0x1c};n=3;
 assert(!ce133_export_poll(&cancel)&&!cancel&&pos==3&&mx==799&&my==0&&!mouse_down&&!ce133_capture);
 pos=0;n=40;for(unsigned i=0;i<n;i++)events[i]=(struct desk_event){.key=0x1c};events[34].key=1;events[35]=(struct desk_event){.mouse=true,.buttons=1};events[36]=(struct desk_event){.mouse=true,.buttons=0};
 assert(!ce133_export_poll(&cancel)&&pos==32);assert(ce133_export_poll(&cancel)&&cancel&&pos==40&&!mouse_down&&!ce133_capture);
 pos=0;assert(ce133_export_poll(&cancel)&&pos==0);puts("PASS: bounded input-only polling, modified Esc ignored, ordinary Esc latched, release and pointer state retained, no command dispatch");}
''')
for cc in ('gcc', 'clang'):
    exe = a.output / (cc + '-poll')
    subprocess.run([cc, '-std=c11', '-g', '-O1', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-pie', '-no-pie', '-I', str(ROOT/'include'),
                    str(a.output/'poll-test.c'), '-o', str(exe)], check=True)
    subprocess.run([str(exe.resolve())], check=True)
