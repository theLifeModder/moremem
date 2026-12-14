import os, smtplib, ssl
from email.message import EmailMessage
from pathlib import Path
keys = ['SMTP_HOST','SMTP_USER','SMTP_PASSWORD','REPORT_TO']
if not all(os.getenv(k) for k in keys):
    print('SMTP secrets not configured; see Actions summary and artifact.')
    raise SystemExit(0)
m = EmailMessage()
m['From'] = os.environ['SMTP_USER']
m['To'] = os.environ['REPORT_TO']
m['Subject'] = 'MoreMem tests: ' + os.environ['RESULT']
m.set_content(os.environ.get('GITHUB_SERVER_URL','') + '/' + os.environ.get('GITHUB_REPOSITORY','') + '/actions/runs/' + os.environ.get('GITHUB_RUN_ID',''))
p = Path('test-results.log')
if p.exists(): m.add_attachment(p.read_bytes(), maintype='text', subtype='plain', filename=p.name)
with smtplib.SMTP_SSL(os.environ['SMTP_HOST'], 465, context=ssl.create_default_context(), timeout=30) as s:
    s.login(os.environ['SMTP_USER'], os.environ['SMTP_PASSWORD']); s.send_message(m)
