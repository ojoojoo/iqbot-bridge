"""
make_preview.py  -  build preview.html, a standalone copy of the control
page with the phrase banks baked in and the bridge's HTTP API faked.

This exists so the interface can be tried on a real iPhone before any
ESP32 hardware arrives. Nothing in it talks to a robot.
"""

import io
import os

import make_page

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "preview.html")

STUB = r"""
/* ---------------------------------------------------------------- */
/* PREVIEW ONLY. No bridge, no robot: fetch is faked below so the    */
/* layout, the phrase filter, the sliders and the tabs can be tried  */
/* on a real phone. Values are invented and change on their own so   */
/* the sensor bars have something to do.                             */
/* ---------------------------------------------------------------- */
(function(){
  var t0 = Date.now();
  function reply(o){
    return Promise.resolve({ json: function(){ return Promise.resolve(o); } });
  }
  function wobble(base, spread){
    return Math.max(4, Math.round(base + (Math.random() - 0.5) * spread));
  }
  window.fetch = function(url){
    var u = String(url);
    if (u.indexOf('/api/state') === 0){
      return reply({ linked:true, caps:0x49, transfer:true,
        peer:'00:1B:DC:0F:XX:XX', saved:'00:1B:DC:0F:XX:XX', ap:false,
        ssid:'preview', ip:'0.0.0.0', rssi:-54, driving:false,
        uptime:Math.round((Date.now()-t0)/1000), heap:262108,
        note:'preview mode - nothing is connected' });
    }
    if (u.indexOf('/api/sensors') === 0){
      return reply({ ok:true, sonar:true,
        l:wobble(70,60), c:wobble(40,50), r:wobble(95,70),
        batt:true, mind:163, body:151, mindpc:76, bodypc:72,
        haveTemp:true, temp:21 });
    }
    if (u.indexOf('/api/dir') === 0){
      return reply({ ok:true, path:'programs', entries:[
        { name:'program1.c', type:0 }, { name:'program2.c', type:0 },
        { name:'program3.c', type:0 }, { name:'program4.c', type:0 },
        { name:'program5.c', type:0 }, { name:'program6.c', type:0 } ] });
    }
    if (u.indexOf('/api/get') === 0){
      var src = '/* preview - the real thing reads this off the robot */\n'
              + 'define(behavior(Main))\n'
              + '  declare(proximity_t p)\n'
              + '  obstacle_avoidance(0)\n'
              + '  ...\n'
              + 'end()\n';
      return reply({ ok:true, path:'programs/program3.c',
                     bytes:src.length, text:src });
    }
    if (u.indexOf('/api/scan') === 0){
      return reply({ ok:true, devices:[
        { name:'I-Droid01', addr:'00:1B:DC:0F:XX:XX' },
        { name:'(unnamed)', addr:'AC:DE:48:00:11:22' } ] });
    }
    if (u.indexOf('a=reg') > 0){
      return reply({ ok:true, values:[3], note:'preview: base 2/5 = 3' });
    }
    var m = u.match(/[?&]a=([a-z0-9]+)/);
    return reply({ ok:true, note:'preview: would send "' + (m ? m[1] : u) + '"' });
  };
})();
"""


def main():
    java = io.open(make_page.APP, encoding="utf-8").read()
    phrases = make_page.java_array(java, "PHRASES")
    sounds = make_page.java_array(java, "SOUNDS")

    html = io.open(make_page.UI, encoding="utf-8").read()
    banks = (make_page.js_array("PHRASES", phrases) + "\n"
             + make_page.js_array("SOUNDS", sounds) + "\n" + STUB)
    html = html.replace("/*BANKS*/", banks)

    # Make it obvious on screen that nothing is real.
    html = html.replace("<h1>I-Droid:01</h1>",
                        '<h1>I-Droid:01 <span style="font-size:11px;color:var(--warn);'
                        'border:1px solid var(--warn);border-radius:5px;padding:1px 5px;'
                        'vertical-align:2px">PREVIEW</span></h1>')

    with io.open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(html)

    print("wrote %s  (%d bytes)" % (OUT, len(html)))


if __name__ == "__main__":
    main()
