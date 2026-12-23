import binascii
import base64
print("hex", binascii.hexlify("Hi"), binascii.unhexlify("4869"))
print("hex2", binascii.unhexlify("AbCd") == chr(171) + chr(205), binascii.b2a_hex("Hi"), binascii.a2b_hex("4869"))
print("b64", base64.b64encode("Man"), base64.b64decode("TWFu"))
print("b64b", base64.b64encode("M"), base64.b64decode("TQ=="), base64.b64encode("Ma"), base64.b64decode("TWE="))
print("url", base64.urlsafe_b64encode("a~b"), base64.urlsafe_b64decode("YX5i") == "a~b")
print("rt", base64.b64decode(base64.b64encode("hello world!")) == "hello world!")
