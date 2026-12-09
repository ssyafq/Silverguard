"""Every word the watch shows, in its four languages (English, Mandarin Chinese, Malay, Tamil).

make_fonts.py reads this file and writes:
  - ui_lang.h: the table the watch looks words up in (uiTr), and the language names;
  - the Chinese and Tamil letters each font needs (only those, to save flash).

Each entry: English (the key the sketch uses), the fonts it is drawn in, the widest it may be (px), then zh, ms, ta.
"%d" / "%s" must stay in every translation (the sketch fills them in), in the same order.
make_fonts.py warns about any translation wider than its space: shorten it and run again.

The Chinese, Malay and Tamil were written by Claude (an AI). Ask a native speaker to check them before real use,
especially the fall screens.
"""

B25 = ['F_BOLD25']               # buttons and Settings rows
M25 = ['F_MED25']

# (english, fonts, max width px, chinese, malay, tamil)
STRINGS = [
    # ---- home ----
    ('No Wi-Fi', ['F_BODY'], 150, '无 Wi-Fi', 'Tiada Wi-Fi', 'Wi-Fi இல்லை'),
    ('PLEASE CONNECT TO WI-FI', B25, 350, '请连接 Wi-Fi', 'SILA SAMBUNG KE WI-FI', 'Wi-Fi உடன் இணைக்கவும்'),
    ('Fall detection active', ['F_BODY', 'F_SMALL'], 250, '跌倒检测已开启', 'Pengesan jatuh aktif', 'விழுதல் கண்காணிப்பு'),
    ('< Quick Help', M25, 175, '< 快速求助', '< Bantuan', '< உதவி'),
    ('Settings >', M25, 150, '设置 >', 'Tetapan >', 'அமைப்பு >'),
    ('Time not set yet', M25, 350, '时间未设置', 'Masa belum ditetapkan', 'நேரம் அமைக்கப்படவில்லை'),
    # the date: weekday, day, month ("SUN, 3 DEC"). Chinese puts the month first: "12月3日 周日" (see homeTick)
    ('%s, %d %s', ['F_SUB'], 350, '%s%d日 %s', '%s, %d %s', '%s, %d %s'),
    ('SUN', ['F_SUB'], 0, '周日', 'AHAD', 'ஞாயிறு'),
    ('MON', ['F_SUB'], 0, '周一', 'ISNIN', 'திங்கள்'),
    ('TUE', ['F_SUB'], 0, '周二', 'SELASA', 'செவ்வாய்'),
    ('WED', ['F_SUB'], 0, '周三', 'RABU', 'புதன்'),
    ('THU', ['F_SUB'], 0, '周四', 'KHAMIS', 'வியாழன்'),
    ('FRI', ['F_SUB'], 0, '周五', 'JUMAAT', 'வெள்ளி'),
    ('SAT', ['F_SUB'], 0, '周六', 'SABTU', 'சனி'),
    ('JAN', ['F_SUB'], 0, '1月', 'JAN', 'ஜன'),
    ('FEB', ['F_SUB'], 0, '2月', 'FEB', 'பிப்'),
    ('MAR', ['F_SUB'], 0, '3月', 'MAC', 'மார்'),
    ('APR', ['F_SUB'], 0, '4月', 'APR', 'ஏப்'),
    ('MAY', ['F_SUB'], 0, '5月', 'MEI', 'மே'),
    ('JUN', ['F_SUB'], 0, '6月', 'JUN', 'ஜூன்'),
    ('JUL', ['F_SUB'], 0, '7月', 'JUL', 'ஜூலை'),
    ('AUG', ['F_SUB'], 0, '8月', 'OGO', 'ஆக'),
    ('SEP', ['F_SUB'], 0, '9月', 'SEP', 'செப்'),
    ('OCT', ['F_SUB'], 0, '10月', 'OKT', 'அக்'),
    ('NOV', ['F_SUB'], 0, '11月', 'NOV', 'நவ'),
    ('DEC', ['F_SUB'], 0, '12月', 'DIS', 'டிச'),

    # ---- Quick Help ----
    ('Quick Help', ['F_HUGE'], 390, '快速求助', 'Bantuan', 'உதவி'),
    ('Get help anytime', ['F_SUB'], 370, '随时获得帮助', 'Bantuan bila-bila masa', 'எப்போதும் உதவி'),
    ('Send help alert', ['F_BTN_XL', 'F_BTN_L'], 240, '发送求助', 'Minta bantuan', 'உதவி அழை'),
    ('Return home', B25, 270, '返回主页', 'Kembali ke utama', 'முகப்புக்குச் செல்'),

    # ---- Settings ----
    ('Settings', ['F_ALERT'], 370, '设置', 'Tetapan', 'அமைப்புகள்'),
    ('Brightness', B25 + ['F_TITLE'], 240, '亮度', 'Kecerahan', 'ஒளிர்வு'),
    ('Sound', B25 + ['F_TITLE'], 240, '声音', 'Bunyi', 'ஒலி'),
    ('Language', B25 + ['F_TITLE'], 240, '语言', 'Bahasa', 'மொழி'),
    ('Emergency contacts', B25 + ['F_TITLE'], 240, '紧急联系人', 'Kenalan kecemasan', 'அவசர தொடர்பு'),
    ('About this watch', B25 + ['F_TITLE'], 240, '关于手表', 'Tentang jam ini', 'கடிகாரம் பற்றி'),
    ('Back to settings', B25, 270, '返回设置', 'Kembali ke tetapan', 'பின்செல்'),

    # ---- Language ----
    ('Choose a language', M25, 370, '选择语言', 'Pilih bahasa', 'மொழியைத் தேர்வுசெய்க'),
    ('More languages coming soon', M25, 370, '更多语言即将推出', 'Bahasa lain akan datang', 'மேலும் மொழிகள் விரைவில்'),

    # ---- Emergency contacts ----
    ('Alerts go to', M25, 300, '警报发送给', 'Amaran dihantar kepada', 'எச்சரிக்கை யாருக்கு'),
    ('Phone calls', M25, 300, '电话', 'Panggilan telefon', 'தொலைபேசி அழைப்பு'),
    ('To change contacts', M25, 300, '更改联系人', 'Tukar kenalan', 'தொடர்புகளை மாற்ற'),
    ('Your caregiver', ['F_BODY_L'], 330, '您的照顾者', 'Penjaga anda', 'உங்கள் காப்பாளர்'),
    ('Caregiver calls you back', ['F_BODY_L'], 330, '照顾者会回电', 'Penjaga akan telefon', 'காப்பாளர் அழைப்பார்'),
    ('Ask your caregiver', ['F_BODY_L'], 330, '请问您的照顾者', 'Tanya penjaga anda', 'காப்பாளரிடம் கேளுங்கள்'),

    # ---- About this watch ----
    ('Version', M25, 300, '版本', 'Versi', 'பதிப்பு'),
    ('Watch name', M25, 300, '手表名称', 'Nama jam', 'கடிகாரப் பெயர்'),
    ('Battery', M25, 300, '电量', 'Bateri', 'பேட்டரி'),
    ('Movement sensor set up', M25, 300, '动作传感器已设置', 'Sensor gerakan sedia', 'அசைவு உணரி தயார்'),
    ('Yes', ['F_BODY_L'], 300, '是', 'Ya', 'ஆம்'),
    ('No (hold side button 3 s)', ['F_BODY_L'], 330, '否（按住侧键 3 秒）', 'Tidak (tekan sisi 3 s)', 'இல்லை (பொத்தான் 3 வி)'),
    ('not set up', ['F_BODY_L'], 300, '未设置', 'belum disediakan', 'அமைக்கவில்லை'),
    ('%d%% (charging)', ['F_BODY_L'], 300, '%d%%（充电中）', '%d%% (mengecas)', '%d%% (சார்ஜ் ஆகிறது)'),

    # ---- Brightness and Sound ----
    ('Screen brightness', M25, 370, '屏幕亮度', 'Kecerahan skrin', 'திரை ஒளிர்வு'),
    ('Screen turns off after 30 s', M25, 370, '30 秒后屏幕关闭', 'Skrin padam selepas 30 s', '30 வி-ல் திரை அணையும்'),
    ('Volume', M25, 370, '音量', 'Kelantangan', 'ஒலியளவு'),
    ('For the voice and alarms', M25, 370, '用于语音和警报', 'Untuk suara dan penggera', 'குரல், அலாரத்திற்கு'),

    # ---- Wi-Fi ----
    ('Wi-Fi name', M25, 290, 'Wi-Fi 名称', 'Nama Wi-Fi', 'Wi-Fi பெயர்'),
    ('Status', M25, 290, '状态', 'Status', 'நிலை'),
    ('Connected', ['F_BODY_L', 'F_SMALL'], 290, '已连接', 'Disambung', 'இணைந்தது'),
    ('None', ['F_BODY_L'], 290, '无', 'Tiada', 'இல்லை'),
    ('Looking for saved Wi-Fi', ['F_BODY_L'], 290, '正在寻找 Wi-Fi', 'Mencari Wi-Fi', 'Wi-Fi தேடுகிறது'),
    ('No saved Wi-Fi yet', ['F_BODY_L'], 290, '没有已保存的 Wi-Fi', 'Tiada Wi-Fi disimpan', 'சேமித்த Wi-Fi இல்லை'),
    ('Choose Wi-Fi', B25 + ['F_TITLE'], 270, '选择 Wi-Fi', 'Pilih Wi-Fi', 'Wi-Fi தேர்வு'),
    ('Remove this Wi-Fi', B25, 270, '删除此 Wi-Fi', 'Buang Wi-Fi ini', 'இந்த Wi-Fi நீக்கு'),
    ('Searching...', ['F_BODY'], 370, '正在搜索...', 'Mencari...', 'தேடுகிறது...'),
    ('No networks found', ['F_BODY'], 370, '未找到网络', 'Tiada rangkaian ditemui', 'நெட்வொர்க் இல்லை'),
    ('Search again', B25, 270, '重新搜索', 'Cari semula', 'மீண்டும் தேடு'),
    ('Strong', ['F_SMALL'], 110, '强', 'Kuat', 'அதிகம்'),
    ('Good', ['F_SMALL'], 110, '良好', 'Baik', 'நல்லது'),
    ('Weak', ['F_SMALL'], 110, '弱', 'Lemah', 'பலவீனம்'),
    ('Saved', ['F_SMALL'], 110, '已保存', 'Disimpan', 'சேமித்தது'),
    ('Open, %s', ['F_SMALL'], 0, '开放，%s', 'Terbuka, %s', 'திறந்த, %s'),
    ('Back', B25, 270, '返回', 'Kembali', 'பின்செல்'),
    ('Scan with your phone', ['F_H2'], 390, '用手机扫描', 'Imbas dengan telefon', 'போனில் ஸ்கேன் செய்க'),
    ('QR code failed', ['F_BODY'], 370, '二维码失败', 'Kod QR gagal', 'QR குறியீடு தோல்வி'),
    ("Can't scan?", B25, 185, '无法扫描？', 'Gagal imbas?', 'வேறு வழி'),
    ('Cancel', B25, 270, '取消', 'Batal', 'ரத்து'),
    ('Join Wi-Fi %s', ['F_SMALL_M'], 0, '连接 Wi-Fi %s', 'Sertai Wi-Fi %s', 'Wi-Fi %s இல் சேரவும்'),
    ('password %s', ['F_SMALL'], 0, '密码 %s', 'kata laluan %s', 'கடவுச்சொல் %s'),
    ('Connecting...', ['F_SMALL_M', 'F_H2', 'F_H1', 'F_BODY_L'], 370, '正在连接...', 'Menyambung...', 'இணைக்கிறது...'),
    ('Phone connected: page opening...', ['F_SMALL_M'], 370, '手机已连接：正在打开页面...',
     'Telefon disambung: membuka...', 'தொலைபேசி இணைந்தது: திறக்கிறது...'),
    ('No page? Open 192.168.4.1 in the browser', ['F_SMALL'], 400, '没有页面？在浏览器打开 192.168.4.1',
     'Tiada halaman? Buka 192.168.4.1', 'பக்கம் இல்லையா? 192.168.4.1 திறக்கவும்'),
    ('Saved password did not work', ['F_SMALL_M'], 370, '已保存的密码无效', 'Kata laluan tidak berfungsi',
     'கடவுச்சொல் வேலை செய்யவில்லை'),
    ('Scan, then type the new password', ['F_SMALL'], 400, '扫描后输入新密码', 'Imbas, taip kata laluan baru',
     'ஸ்கேன் செய்து புதிய கடவுச்சொல் இடுக'),
    ('Could not connect', ['F_SMALL_M'], 370, '无法连接', 'Tidak dapat menyambung', 'இணைக்க முடியவில்லை'),
    ('Check the password, try again on the phone', ['F_SMALL'], 400, '请检查密码，在手机上重试',
     'Semak kata laluan, cuba lagi', 'கடவுச்சொல் சரிபார்த்து மீண்டும் முயல்க'),
    ('Wi-Fi Connected', ['F_ALERT'], 390, 'Wi-Fi 已连接', 'Wi-Fi disambung', 'Wi-Fi இணைந்தது'),
    ('Done', B25, 270, '完成', 'Selesai', 'முடிந்தது'),

    # ---- fall screens ----
    ('Fall detected', ['F_ALERT', 'F_TITLE'], 390, '检测到跌倒', 'Jatuh dikesan', 'விழுதல் கண்டது'),
    ("I'm OK", ['F_BTN_L', 'F_BOLD25'], 160, '我没事', 'Saya OK', 'நான் நலம்'),
    ('Call for help', ['F_BTN_L', 'F_BOLD25'], 160, '呼叫求助', 'Minta tolong', 'உதவி அழை'),
    ('Need help', ['F_BTN_L'], 270, '需要帮助', 'Perlu bantuan', 'உதவி தேவை'),
    ('Answer out loud', ['F_H1', 'F_H2'], 370, '请大声回答', 'Jawab dengan kuat', 'சத்தமாகப் பதில் சொல்க'),
    ('Are you okay?', ['F_H1', 'F_H2'], 370, '您还好吗？', 'Anda okey?', 'நீங்கள் நலமா?'),
    ('Listening...', ['F_H2'], 390, '正在聆听...', 'Sedang mendengar...', 'கேட்கிறது...'),
    ("I'm done talking", B25, 270, '我说完了', 'Saya sudah cakap', 'பேசி முடித்தேன்'),
    ('Listen to the question,', M25, 370, '请听问题，', 'Dengar soalan,', 'கேள்வியைக் கேளுங்கள்,'),
    ('then answer out loud', M25, 370, '然后大声回答', 'kemudian jawab dengan kuat', 'பின் சத்தமாகப் பதில் சொல்க'),
    ('Tap a button, or press the', M25, 370, '如果您没事，请点按钮', 'Tekan butang, atau tekan', 'நலம் என்றால் தொடுக'),
    ('side button if you are OK', M25, 370, '或按侧键', 'butang sisi jika anda OK', 'அல்லது பக்கப் பொத்தான்'),
    ('Sending alert...', ['F_H2'], 390, '正在发送警报...', 'Menghantar amaran...', 'எச்சரிக்கை அனுப்புகிறது...'),
    ('No answer.', B25, 370, '没有回答。', 'Tiada jawapan.', 'பதில் இல்லை.'),
    ('Alerting caregiver in %d s', B25, 370, '%d 秒后通知照顾者', 'Maklum penjaga dalam %d s', '%d வி-ல் உதவி அழைக்கும்'),
    ("Sorry, I didn't catch that", ['F_BODY_L', 'F_H1', 'F_H2'], 370, '抱歉，我没听清楚', 'Maaf, saya tak dengar',
     'மன்னிக்கவும், கேட்கவில்லை'),
    ('Sorry, please say it again', ['F_BODY_L', 'F_H1', 'F_H2'], 370, '抱歉，请再说一次', 'Maaf, sila ulang',
     'மீண்டும் சொல்லுங்கள்'),

    # ---- checking, you're OK, help ----
    ('Checking...', ['F_HUGE', 'F_ALERT'], 390, '检查中...', 'Menyemak...', 'சரிபார்க்கிறது...'),
    ('Checking your answer.', ['F_SUB'], 380, '正在检查您的回答。', 'Menyemak jawapan anda.', 'பதிலைச் சரிபார்க்கிறது.'),
    ('Please wait.', ['F_SUB'], 380, '请稍候。', 'Sila tunggu.', 'காத்திருக்கவும்.'),
    ("You're OK", ['F_TITLE_XL', 'F_ALERT'], 390, '您没事', 'Anda OK', 'நீங்கள் நலம்'),
    ('Fall event recorded.', M25, 370, '已记录跌倒事件。', 'Kejadian jatuh direkod.', 'விழுதல் பதிவானது.'),
    ('Alert cancelled.', M25, 370, '警报已取消。', 'Amaran dibatalkan.', 'எச்சரிக்கை ரத்தானது.'),
    ('Help requested', ['F_TITLE_XL', 'F_ALERT'], 390, '已请求帮助', 'Bantuan diminta', 'உதவி கோரப்பட்டது'),
    ('Notifying caregiver...', ['F_BODY_L'], 390, '正在通知照顾者...', 'Memaklumkan penjaga...', 'தெரிவிக்கிறது...'),
    ('Sending now', M25 + ['F_SMALL_M'], 370, '正在发送', 'Sedang dihantar', 'அனுப்புகிறது'),
    ('Not sent yet. Trying again', M25 + ['F_SMALL_M'], 370, '尚未发送，正在重试', 'Belum dihantar. Cuba lagi',
     'அனுப்பவில்லை. மீண்டும் முயல்கிறது'),
    ('Not sent yet. Trying again in %d s', M25 + ['F_SMALL_M'], 370, '尚未发送，%d 秒后重试',
     'Belum dihantar. Cuba dalam %d s', 'அனுப்பவில்லை. %d வி-ல் மீண்டும்'),
    ('Not sent. Check the Wi-Fi.', M25 + ['F_SMALL_M'], 370, '未发送，请检查 Wi-Fi。', 'Tidak dihantar. Semak Wi-Fi.',
     'அனுப்பவில்லை. Wi-Fi சரிபார்க்கவும்.'),
    ('Sent to your caregiver', M25 + ['F_SMALL_M'], 370, '已发送给您的照顾者', 'Dihantar kepada penjaga anda',
     'காப்பாளருக்கு அனுப்பப்பட்டது'),
    ('Caregiver notified', M25 + ['F_SMALL_M'], 370, '已通知照顾者', 'Penjaga dimaklumkan', 'காப்பாளருக்குத் தெரிவிக்கப்பட்டது'),
]

# The language list shows each language in its own script, whatever the watch is set to.
LANG_NATIVE = ['English', '中文', 'Bahasa Melayu', 'தமிழ்']
LANG_NATIVE_FONTS = ['F_BOLD25', 'F_MED25']
LANG_CODES = ['en', 'zh', 'ms', 'ta']   # sent to the voice server with each check-in
