"""Exercise the compiled Qt application through a POSIX virtual COM pair."""
import json
import os
import select
import subprocess
import sys
import tempfile
import time

if os.name != 'posix':
    print('SKIP: virtual COM test uses a POSIX pseudo-terminal')
    sys.exit(0)
import pty
import termios

with tempfile.TemporaryDirectory() as folder:
    master, slave = pty.openpty()
    env = dict(os.environ, QT_QPA_PLATFORM='offscreen', XDG_DATA_HOME=folder)
    process = subprocess.Popen([sys.argv[1], '--port', os.ttyname(slave)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    buffer = bytearray()
    def receive(predicate, timeout=5):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if b'\n' in buffer:
                line, _, rest = buffer.partition(b'\n')
                buffer[:] = rest
                message = json.loads(line)
                if predicate(message):
                    return message
            elif select.select([master], [], [], .05)[0]:
                buffer.extend(os.read(master, 4096))
        raise AssertionError('Expected UART response not received')
    def state(status):
        return receive(lambda m:m['type']=='state' and m['data']['status']==status)['data']
    def command(payload):
        os.write(master, json.dumps(payload).encode()+b'\n')
    try:
        state('idle')
        assert termios.tcgetattr(slave)[4:6] == [termios.B9600,termios.B9600]
        os.write(master,b'{"event":"set_')
        time.sleep(.1)
        os.write(master,b'duration","seconds":900}\r\n')
        assert state('ready')['remaining_ms']==900000
        command({'event':'start_pause'}); state('running')
        command({'event':'pause'}); paused=state('paused')['remaining_ms']
        command({'event':'extend','seconds':60})
        assert state('paused')['remaining_ms']==paused+60000
        command({'event':'resume'}); state('running')
        command({'event':'reset'})
        assert state('ready')['remaining_ms']==900000
        os.write(master,b'x'*513+b'\n{bad}\n')
        receive(lambda m:m.get('code')=='frame_too_long')
        receive(lambda m:m.get('code')=='invalid_json')
        command({'event':'set_duration','seconds':1}); state('ready')
        command({'event':'start'}); state('running')
        receive(lambda m:m['type']=='expired')
        assert state('expired')['remaining_ms']<=0
        print('Qt application UART 9600 roundtrip: OK')
    finally:
        process.terminate()
        _, errors = process.communicate(timeout=5)
        os.close(master); os.close(slave)
