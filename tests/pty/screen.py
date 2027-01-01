import re
import unicodedata

TOKEN = re.compile(r"\x1b\[([?>=]?)([\d;]*)([ -/]*)([@-~])|\x1b\][^\x07\x1b]*(?:\x07|\x1b\\)|\x1bP.*?\x1b\\"
                   r"|\x1b[ -/]*[0-OQ-Z\\^-~]|[^\x1b]", re.S)
ANSWERS = {("", "", "c"): b"\x1b[?62;22c", ("", "6", "n"): b"\x1b[1;1R"}
COLOURS = {31: "r", 32: "g", 33: "y", 36: "c", 90: "m"}
BLANK = (" ", " ")


class Screen:
    def __init__(self, width, height):
        self.modes = {}
        self.rest = ""
        self.pen = {"colour": 39, "bold": False, "inverted": False}
        self.main = []
        self.x = self.y = 0
        self.saved = (0, 0)
        self.left = 0
        self.said = ""
        self.resize(width, height)

    def resize(self, width, height):
        self.width, self.height = width, height
        self.main = [(old + new)[:width] for old, new in zip(self.main + [[]] * height, self.blank())]
        self.cells = self.blank() if self.modes.get(1049) else self.main
        self.x, self.y = min(self.x, width - 1), min(self.y, height - 1)

    def blank(self):
        return [[BLANK] * self.width for _ in range(self.height)]

    def text(self):
        return "\n".join("".join(letter for letter, _ in row).rstrip() for row in self.cells)

    def looks(self):
        return "\n".join("".join(look for letter, look in row if letter).rstrip() for row in self.cells)

    def look_of(self, text):
        for letters, looks in zip(self.text().split("\n"), self.looks().split("\n")):
            if text in letters:
                return looks[letters.index(text):][:len(text)]
        return "not shown"

    def feed(self, text):
        asked = []
        self.said += text
        text = self.rest + text
        at = 0
        while found := TOKEN.match(text, at):
            at = found.end()
            if found.group(4):
                asked.append((found.group(1), found.group(2), found.group(4)))
                self.control(*asked[-1])
            elif len(found.group()) == 1:
                self.letter(found.group())
        self.rest = text[at:]
        return [ANSWERS[each] for each in asked if each in ANSWERS]

    def look(self, seen):
        if seen == " " and not self.pen["inverted"]:
            return " "
        letter = COLOURS.get(self.pen["colour"], " " if self.pen["colour"] == 39 else "?")
        letter = "b" if self.pen["bold"] and letter == " " else letter
        return (letter.upper() if letter != " " else "#") if self.pen["inverted"] else letter

    def down(self):
        if self.y == self.height - 1:
            self.cells.append([BLANK] * self.width)
            del self.cells[0]
        else:
            self.y += 1

    def letter(self, letter):
        if letter == "\r":
            self.x = 0
        elif letter == "\n":
            self.down()
        elif letter == "\b":
            self.x = max(0, self.x - 1)
        elif letter >= " " and not unicodedata.combining(letter):
            wide = 2 if unicodedata.east_asian_width(letter) in "WF" else 1
            if self.x + wide > self.width:
                self.x = 0
                self.down()
            self.cells[self.y][self.x:self.x + wide] = [(letter, self.look(letter))] + [("", "")] * (wide - 1)
            self.x += wide

    def control(self, mark, given, final):
        numbers = [int(n or 0) for n in given.split(";")]
        count = max(1, numbers[0])
        if mark == "?" and final in "hl":
            for mode in numbers:
                self.mode(mode, final == "h")
        elif mark:
            return
        elif final == "m":
            self.paint(numbers)
        elif final in "Hf":
            self.y = min(count, self.height) - 1
            self.x = min(max(1, numbers[1] if len(numbers) > 1 else 1), self.width) - 1
        elif final in "AB":
            self.y = min(max(0, self.y + (count if final == "B" else -count)), self.height - 1)
        elif final in "CD":
            self.x = min(max(0, self.x + (count if final == "C" else -count)), self.width - 1)
        elif final == "G":
            self.x = min(self.width, count) - 1
        elif final == "X":
            self.erase(self.y, self.x, min(self.x + count, self.width))
        elif final == "K":
            self.erase(self.y, *{0: (self.x, self.width), 1: (0, self.x + 1), 2: (0, self.width)}[numbers[0]])
        elif final == "J":
            self.erase(self.y, self.x if numbers[0] == 0 else 0, self.width)
            for y in range(self.y + 1 if numbers[0] == 0 else 0, self.height):
                self.erase(y, 0, self.width)

    def erase(self, row, first, last):
        self.cells[row][first:last] = [BLANK] * (last - first)

    def paint(self, numbers):
        for number in numbers:
            if number in (0, 39) or 30 <= number <= 37 or 90 <= number <= 97:
                self.pen["colour"] = number or 39
            if number in (0, 1, 22):
                self.pen["bold"] = number == 1
            if number in (0, 7, 27):
                self.pen["inverted"] = number == 7

    def mode(self, mode, on):
        entering = on and not self.modes.get(1049)
        self.modes[mode] = on
        if mode == 1049 and entering:
            self.saved = (self.x, self.y)
            self.cells = self.blank()
        elif mode == 1049 and not on:
            self.left += 1
            self.cells = self.main
            self.x, self.y = self.saved
