#!/usr/bin/env python3
"""MiOS 15.17-15.24: servidor local de navegador dedicado (Windows)."""
import argparse
import hmac
import ipaddress
import secrets
from contextlib import ExitStack
from http.server import HTTPServer, BaseHTTPRequestHandler
from io import BytesIO
from urllib.parse import urlsplit, parse_qs, urlencode, quote

HOSTS = {'localhost:8223', '127.0.0.1:8223', '10.0.2.2:8223'}
HOME = 'http://10.0.2.2:8223/'
HTML = b'''<!doctype html><html lang="es"><meta charset="utf-8"><title>MiOS - Windows 8223</title><body><h1>MiOS conectado a Windows</h1><p>Puerto 8223 activo. HTTP local correcto.</p><p>ARGOS Browser interactivo: F2 URL, F3 Google Academico, F8 texto.</p><p><a href="#fin">Ir al final de la prueba</a></p><p><a href="https://example.com/">Pagina de ejemplo</a></p><label>Campo de prueba <input placeholder="Escribe desde MiOS"></label><div style="height:700px"></div><p id="fin">Fin de la pagina de prueba.</p></body></html>'''
HOME_DATA = 'https://mios.invalid/'
KEYS = {'tab':'Tab','enter':'Enter','backspace':'Backspace','delete':'Delete'}
SCROLL = {'up':(0,-180),'down':(0,180),'left':(-180,0),'right':(180,0),'pgup':(0,-520),'pgdn':(0,520)}
ACTIONS = {'view','go','search','type','home','back','forward','reload'} | set(KEYS) | set(SCROLL)


def normalize_url(value):
    value = value.strip()
    if value.lower() in ('host','pc8223','hostpage',HOME,'http://127.0.0.1:8223/','http://localhost:8223/'):
        return HOME_DATA
    if not value or len(value) > 160 or any(ord(c) < 33 or ord(c) >= 127 for c in value):
        raise ValueError('URL invalida')
    if '://' not in value:
        if value.lower().startswith(('javascript:', 'data:', 'file:', 'about:')):
            raise ValueError('Esquema no admitido')
        value = 'https://' + value
    p = urlsplit(value)
    if p.scheme not in ('http','https') or not p.hostname or p.username is not None or p.password is not None:
        raise ValueError('Solo HTTP/HTTPS sin credenciales')
    if blocked_host(p.hostname):
        raise ValueError('Destino local no admitido')
    return value


def blocked_host(name):
    name = (name or '').lower().rstrip('.')
    if not name or name == 'localhost' or name.endswith(('.localhost','.local')) or '.' not in name and ':' not in name:
        return True
    try:
        return not ipaddress.ip_address(name).is_global
    except ValueError:
        return False


def allowed_request(headers):
    return (headers.get('Host','').lower() in HOSTS and
            headers.get('User-Agent') == 'MiOS/2.0' and
            not any(headers.get(k) for k in ('Origin','Referer','Sec-Fetch-Site','Sec-Fetch-Mode','Sec-Fetch-Dest')))


def decode_action(query, token):
    q = parse_qs(query, keep_blank_values=True, strict_parsing=True, max_num_fields=3)
    if set(q) != {'t','a','v'} or any(len(v)!=1 for v in q.values()):
        raise ValueError('Solicitud invalida')
    if not hmac.compare_digest(q['t'][0], token):
        raise PermissionError('Sesion invalida')
    action, raw = q['a'][0], q['v'][0]
    if action not in ACTIONS or len(raw)>320 or len(raw)%2 or any(c not in '0123456789abcdef' for c in raw):
        raise ValueError('Accion invalida')
    value=bytes.fromhex(raw).decode('ascii')
    if any(ord(c)<32 or ord(c)>=127 for c in value) or (action in ('go','search','type')) != bool(value):
        raise ValueError('Entrada invalida')
    return action,value


def field(value, size):
    raw=value.encode('ascii','replace')[:size-1]
    return raw+b'\0'*(size-len(raw))


def execute(page, action, value):
    if action=='go':
        target=normalize_url(value)
        if target==HOME_DATA and page.url=='about:blank':page.set_content(HTML.decode('ascii'))
        else:page.goto(target, wait_until='domcontentloaded', timeout=12000)
    elif action=='search': page.goto('https://scholar.google.com/scholar?'+urlencode({'q':value}), wait_until='domcontentloaded', timeout=12000)
    elif action=='home':
        if page.url=='about:blank':page.set_content(HTML.decode('ascii'))
        else:page.goto(HOME_DATA, wait_until='domcontentloaded', timeout=12000)
    elif action=='back': page.go_back(wait_until='domcontentloaded',timeout=12000)
    elif action=='forward': page.go_forward(wait_until='domcontentloaded',timeout=12000)
    elif action=='reload':
        if page.url=='about:blank':page.set_content(HTML.decode('ascii'))
        else:page.reload(wait_until='domcontentloaded',timeout=12000)
    elif action in SCROLL: page.mouse.wheel(*SCROLL[action])
    elif action in KEYS: page.keyboard.press(KEYS[action])
    elif action=='type': page.keyboard.insert_text(value)
    if action!='view': page.wait_for_timeout(120)


def run_host(channel, url, text_only, headless=False, executable=None):
    token=secrets.token_hex(16)
    page=None
    with ExitStack() as stack:
        if not text_only:
            try:
                from playwright.sync_api import sync_playwright
                from PIL import Image
            except ImportError:
                raise SystemExit('Instala en Windows: py -m pip install playwright pillow')
        class Handler(BaseHTTPRequestHandler):
            protocol_version='HTTP/1.0'
            def setup(self):
                super().setup();self.connection.settimeout(25)
            def log_message(self, fmt, *args):
                pass  # Nunca escribir tokens ni URLs de control en el registro.
            def send_data(self,code,mime,data,head=False):
                self.send_response(code);self.send_header('Content-Type',mime);self.send_header('Content-Length',str(len(data)));self.send_header('Cache-Control','no-store');self.send_header('X-Content-Type-Options','nosniff');self.send_header('Connection','close');self.end_headers()
                if not head:
                    try:self.wfile.write(data)
                    except (BrokenPipeError,ConnectionResetError,TimeoutError):pass
            def screenshot(self):
                shot=page.screenshot(type='png',timeout=12000,scale='css',animations='disabled')
                with Image.open(BytesIO(shot)) as img:
                    img=img.convert('RGB')
                    if img.size!=(800,600):img=img.resize((800,600),Image.Resampling.BILINEAR)
                    return img.tobytes()
            def respond(self,head=False):
                if self.headers.get('Host','').lower() not in HOSTS:
                    return self.send_data(403,'text/plain',b'Host no permitido',head)
                if self.path=='/health':return self.send_data(200,'text/plain',b'MIOS OK',head)
                if self.path=='/':return self.send_data(200,'text/html; charset=utf-8',HTML,head)
                if self.path=='/frame':
                    if page is None:return self.send_data(503,'text/plain',b'Vista desactivada',head)
                    if not allowed_request(self.headers):return self.send_data(403,'text/plain',b'Cliente no permitido',head)
                    try:return self.send_data(200,'application/octet-stream',b'MIOSRGB1'+self.screenshot(),head)
                    except Exception:return self.send_data(503,'text/plain',b'Captura no disponible',head)
                if self.path=='/session':
                    if not allowed_request(self.headers):return self.send_data(403,'text/plain',b'Cliente no permitido',head)
                    if page is None:return self.send_data(503,'text/plain',b'Vista desactivada',head)
                    return self.send_data(200,'text/plain',token.encode('ascii'),head)
                if self.path.startswith('/control?'):
                    if head or not allowed_request(self.headers):return self.send_data(403,'text/plain',b'Cliente no permitido',head)
                    if page is None:return self.send_data(503,'text/plain',b'Vista desactivada')
                    try:action,value=decode_action(self.path.split('?',1)[1],token)
                    except (ValueError,PermissionError,UnicodeError):return self.send_data(400,'text/plain',b'Solicitud rechazada')
                    status='Conectado | '+action
                    try:execute(page,action,value)
                    except ValueError:status='URL o entrada no admitida.'
                    except Exception:status='Accion incompleta o pagina no disponible.'
                    try:
                        address=HOME if page.url=='about:blank' else HOME+page.url[len(HOME_DATA):] if page.url==HOME_DATA or page.url.startswith(HOME_DATA+'#') else page.url
                        data=b'MIOSRGB2'+field(address,512)+field(status,64)+self.screenshot()
                        return self.send_data(200,'application/octet-stream',data)
                    except Exception:return self.send_data(503,'text/plain',b'Captura no disponible')
                return self.send_data(404,'text/plain',b'No encontrado',head)
            def do_GET(self):self.respond()
            def do_HEAD(self):self.respond(True)
        try:server=stack.enter_context(HTTPServer(('127.0.0.1',8223),Handler))
        except OSError as exc:raise SystemExit('Puerto 8223 no disponible: '+str(exc))
        if not text_only:
            pw=stack.enter_context(sync_playwright())
            opts={'headless':headless}
            if executable:opts['executable_path']=executable
            else:opts['channel']=channel
            try:browser=pw.chromium.launch(**opts)
            except Exception as exc:raise SystemExit('No se pudo iniciar el navegador: '+str(exc))
            stack.callback(browser.close)
            ctx=browser.new_context(viewport={'width':800,'height':600},device_scale_factor=1,accept_downloads=False,service_workers='block')
            # No solicitudes desde la pagina al servicio local ni a IP privadas literales.
            def guard(route):
                try:
                    p=urlsplit(route.request.url)
                    if route.request.url==HOME_DATA and route.request.is_navigation_request():
                        return route.fulfill(status=200,content_type='text/html; charset=utf-8',body=HTML)
                    if p.hostname=='mios.invalid':return route.abort()
                    if p.scheme in ('http','https') and blocked_host(p.hostname):return route.abort()
                except ValueError:return route.abort()
                route.continue_()
            ctx.route('**/*',guard)
            page=ctx.new_page()
            # Mantener una sola pestana controlada; los popups no se redirigen al host.
            ctx.on('page',lambda other: other.close() if other!=page else None)
            page.on('dialog',lambda dialog:dialog.dismiss())
            # Initial page can be rendered without a network request.
            if normalize_url(url)==HOME_DATA:page.set_content(HTML.decode('ascii'))
            else:
                try:page.goto(normalize_url(url),wait_until='domcontentloaded',timeout=12000)
                except Exception:
                    if page.url=='about:blank':page.set_content(HTML.decode('ascii'))
                    else:raise
        print('MiOS Host 8223 - navegador dedicado interactivo',flush=True)
        print('Windows: http://127.0.0.1:8223/ | MiOS: hostview o gbrowser',flush=True)
        print('Mantenga esta ventana abierta. Ctrl+C para detener.',flush=True)
        try:server.serve_forever()
        except KeyboardInterrupt:pass


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--host',action='store_true',help='Iniciar servidor (tambien es el modo predeterminado)')
    p.add_argument('--text-only',action='store_true')
    p.add_argument('--channel',choices=['msedge','chrome'],default='msedge')
    p.add_argument('--url',default=HOME)
    p.add_argument('--headless',action='store_true',help=argparse.SUPPRESS)
    p.add_argument('--executable',help=argparse.SUPPRESS)
    a=p.parse_args();run_host(a.channel,a.url,a.text_only,a.headless,a.executable)

if __name__=='__main__':main()
