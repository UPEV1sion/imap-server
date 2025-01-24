import sys

with open(sys.argv[1], "r+") as file:
    new_content = ""
    for line in file:
        new_content += line.replace("\n", "\r\n")
    file.seek(0)
    file.write(new_content)
    file.truncate()
