#!/usr/bin/env python3
"""Allow the Android 11 handoff while a charger is attached.

The stock USB charger starts the OTG controller (USBCMD Run/Stop bit 0) even
though the gadget is not connected to a computer (gadget/connected == 0, which
the launcher still checks). The engine guard originally accepted only the
clock-gated or fully idle USB state, so a charger blocked every launch.
Allow the exact observed charger state: OTG controller Run/Stop set and every
other controller register identical to the idle state.
"""
import pathlib

PORT = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/port-oreo/boot')

def patch(path, old, new, count=1):
    s = path.read_text()
    assert s.count(old) == count, (path, s.count(old), old[:90])
    path.write_text(s.replace(old, new, count))

p = PORT / 'handoff/engine-guard.h'
if 'pws_usb_charger' not in p.read_text():
    patch(p,
"""static int pws_dcp_ctrl_valid(const struct pws_native_report *r)
""",
"""/* A charger (not a computer: the launcher refuses gadget/connected=1) starts
 * the OTG core's Run/Stop bit. Accept only that one bit changing; every other
 * controller register must still match the idle state pws_usb_idle checks. */
static int pws_usb_charger(const struct pws_native_report *r)
{
    struct pws_native_report t;
    if(r->usb_sampled!=1 || !(r->usb[0].command&1u))return 0;
    t=*r;
    t.usb[0].command&=~1u;
    return pws_usb_idle(&t);
}
static int pws_dcp_ctrl_valid(const struct pws_native_report *r)
""")
    patch(p,
"""    if(r->gate[9] && (r->gate[9]!=3 || !pws_usb_idle(r)))return 0;
""",
"""    if(r->gate[9] && (r->gate[9]!=3 ||
       (!pws_usb_idle(r) && !pws_usb_charger(r))))return 0;
""")

# Keep the guard unit test aligned with the charger exception.
t = PORT / 'handoff/tests/test-engine-guard.c'
old_t = """    for(i=0;i<2;i++){
        REJECT(r.usb[i].id^=1);REJECT(r.usb[i].cap^=1);REJECT(r.usb[i].dciversion=0);REJECT(r.usb[i].dccparams=0);
        REJECT(r.usb[i].command|=1);REJECT(r.usb[i].command|=2);REJECT(r.usb[i].prime=1);REJECT(r.usb[i].flush=1);REJECT(r.usb[i].endpoints=1);REJECT(r.usb[i].mode^=1);
    }
"""
new_t = """    for(i=0;i<2;i++){
        REJECT(r.usb[i].id^=1);REJECT(r.usb[i].cap^=1);REJECT(r.usb[i].dciversion=0);REJECT(r.usb[i].dccparams=0);
        if(i==0){r=observed;r.usb[0].command|=1u;PASS(pws_engine_fields_ok(&r));}
        else REJECT(r.usb[i].command|=1);
        REJECT(r.usb[i].command|=2);REJECT(r.usb[i].prime=1);REJECT(r.usb[i].flush=1);REJECT(r.usb[i].endpoints=1);REJECT(r.usb[i].mode^=1);
    }
"""
if old_t in t.read_text():
    patch(t, old_t, new_t)

print('round9 charger boot edits applied')
