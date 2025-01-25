# IMAP-Server

In minimalistic IMAP-Server written in C, with following feature subset:

## Feature-Overview

- LOGIN
- LOGOUT
- CREATE
- LIST
- STORE
- EXPUNGE
- SELECT
- FETCH
- SEARCH
- CAPABILITY

> [!WARNING]  
> Ensure \crlf email endings!

### LOGIN
```bash
  <tag> LOGIN <email> <password>
```

### LOGOUT
```bash
  <tag> LOGOUT
```

### CREATE

creates an subfolder of INBOX.
```bash
  <tag> CREATE <subfolder of INBOX>
```

### LIST 

lists all folders with its attributes according to the arguments.
```bash
  <tag> LIST <reference> <pattern>
```
reference: a subfolder, where the search should originate.

pattern:
mailbox name with possible wildcards.

wildcards:
- *: any char 0 or more times, recursive
- %: any char 0 or more times, non-recursive (implicit with "")

### STORE

controls the flags of the emails.

```bash
  <tag> STORE <message-set> <action> (\<flag 1> \<flag 2> ...)
```
message-set:
the number of messages, sorted ascending by last modified.
- n:m: n to m including m
- *: all messages
- n,m,k: the messages n,m,k

actions:
- +FLAGS: add flags
- -FLAGS: remove flags
- =FLAGS: replace flags

flags:
- Answered: answered messages
- Flagged: flagged (important) messages
- Seen: seen message
- Deleted: deleted messages


### EXPUNGE

Deletes all messages marked as deleted.
```bash
  <tag> EXPUNGE
```


### SELECT
selects a mailbox.
```bash
  <tag> SELECT <mailbox>
```

### FETCH 
fetches a specific part of an email according to its arguments.
```bash
  <tag> FETCH <message-set> <data-item>
```

data-item:
- FLAGS: all flags of the email
- BODY[]: the whole email (including headers)
- BODY[HEADER]: the headers of the email
- BODY[HEADER.FIELDS (<header 1> <header 2> ...)]: only the specified headers of the email
- BODY[HEADER.FIELDS.NOT (<header 1> <header 2> ...)]: the complementary headers of the specified
- BODY[TEXT]: the plaintext of the email
- BODY[\<number>]: the specified mime part of the message


### SEARCH
searches after specified arguments and returns the message numbers

```bash
  <tag> SEARCH <search-token> "optional-argument"
```

search-tokens:

| <search-token> | Number of arguments |
|----------------|---------------------|
| ALL            | 0                   |
| ANSWERED       | 0                   |
| UNANSWERED     | 0                   |
| FLAGGED        | 0                   |
| UNFLAGGED      | 0                   |
| SEEN           | 0                   |
| UNSEEN         | 0                   |
| DELETED        | 0                   |
| UNDELETED      | 0                   |
| BCC            | 1                   |
| CC             | 1                   |
| FROM           | 1                   |
| TO             | 1                   |
| SUBJECT        | 1                   |
| BODY           | 1                   |
| TEXT           | 1                   |

"ANDing" is implicit e.g. FLAGGED SEEN...

### CAPABILITY
sends the capabilities of the server.



