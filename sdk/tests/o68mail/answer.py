"""О68: the answer Mail.mvx sent: at the SMTP server and in the folder of sent ones.   answer.py <state dir>"""
import email
import email.policy
import sys

a = open(sys.argv[1] + '/smtp.eml', 'rb').read()
b = open(sys.argv[1] + '/sent.eml', 'rb').read()
text = email.message_from_bytes(b, policy=email.policy.default).get_content().replace('\r\n', '\n')
head, _, rest = a.partition(b'\r\n')
m = email.message_from_bytes(b, policy=email.policy.default)
log = open(sys.argv[1] + '/imap.log').read()
want = {
    'whom to': (head, b'X-Rcpt: maria.home@example.org'),
    'the copy is the letter': (rest, b),
    'subject': (m['Subject'], 'Re: Во сколько поезд?'),
    'the text': (text.startswith('I have the book.\n') and 'Bye' in text and '> Привет!' in text, True),
    'the answered one named': (bool(m['In-Reply-To']), True),
    'marked as answered': ('\\Answered' in log, True),
    'a goodbye': (log.rstrip().endswith('LOGOUT'), True),
}
bad = [k for k, (x, y) in want.items() if x != y]
for k in bad:
    print('WRONG:', k, want[k][0], want[k][1])
sys.exit(bool(bad))
