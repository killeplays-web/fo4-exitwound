	.intel_syntax noprefix
	.text
	.globl _start
_start:
# --- new export target: SetOverlayHidden(bool) that also clears the highlight when hiding (0x180153160)
SetOverlayHidden2:
	push rbx
	sub rsp, 0x20
	mov ebx, ecx
	test bl, bl
	jz 1f
	call ClearHighlight
1:
	mov ecx, ebx
	add rsp, 0x20
	pop rbx
	jmp SetOverlayHidden
	.p2align 4, 0xcc
# --- replaces "call ClearHighlight" right before VATS Unchained creates a highlight
CreateGate:
	cmp byte ptr [rip + hidden], 0
	je 3f
	sub rsp, 0x28
	call qword ptr [rip + GetTickCount64_iat]
	add rsp, 0x28
	sub rax, qword ptr [rip + lastBeat]
	cmp rax, 5000
	ja 2f
	add rsp, 8             # hidden and renewed: don't create a highlight (drop our return address)
	jmp SkipCreate
2:
	mov byte ptr [rip + hidden], 0   # nobody renewed it for 5 s: let highlighting come back
3:
	jmp ClearHighlight     # as before (tail call: returns to the creation code)
