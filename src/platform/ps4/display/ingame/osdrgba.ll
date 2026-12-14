; Adapted from VCFG overlay/osd8.ll (MIT License, copyright 2026 VCFG contributors).
; See VCFG-LICENSE.txt in this directory.
; user_sgprs=2
; tgid_y=1
; table: +0x20 T#current, +0x210 V#rgba (tightly packed RGBA8 content rectangle),
;        +0x220 {reserved, reserved, osd_xy, osd_wh}.
; osd_xy: x in low 16 bits, y in high 16 bits; osd_wh: exact pixel width/height in the same order.
; Dispatch ceil(width/8) by ceil(height/8) groups; out-of-rectangle lanes exit before buffer reads.
; Source bytes are straight-alpha RGBA. VCFG's VideoOut descriptor maps component 0 to B,
; component 1 to G, and component 2 to R, so red and blue are swapped before image.store.
; Destination alpha is retained for an opaque game surface.
target triple = "amdgcn--"
declare <4 x float> @llvm.amdgcn.image.load.2d.v4f32.i32(i32 immarg, i32, i32, <8 x i32>, i32 immarg, i32 immarg)
declare void @llvm.amdgcn.image.store.2d.v4f32.i32(<4 x float>, i32 immarg, i32, i32, <8 x i32>, i32 immarg, i32 immarg)
declare i32 @llvm.amdgcn.raw.buffer.load.i32(<4 x i32>, i32, i32, i32 immarg)

define amdgpu_cs void @main(ptr addrspace(4) inreg %tbl, i32 inreg %gx, i32 inreg %gy, i32 %tid) #0 {
entry:
  %lx = and i32 %tid, 7
  %ly = lshr i32 %tid, 3
  %bxp = shl i32 %gx, 3
  %byp = shl i32 %gy, 3
  %qx = add i32 %bxp, %lx
  %qy = add i32 %byp, %ly
  %prcfg = getelementptr i8, ptr addrspace(4) %tbl, i64 544
  %rcfg = load <4 x i32>, ptr addrspace(4) %prcfg, align 16, !invariant.load !0
  %xy = extractelement <4 x i32> %rcfg, i32 2
  %wh = extractelement <4 x i32> %rcfg, i32 3
  %pw = and i32 %wh, 65535
  %ph = lshr i32 %wh, 16
  %inx = icmp ult i32 %qx, %pw
  %iny = icmp ult i32 %qy, %ph
  %in = and i1 %inx, %iny
  br i1 %in, label %pixel, label %done

pixel:
  %pvx = getelementptr i8, ptr addrspace(4) %tbl, i64 528
  %vpix = load <4 x i32>, ptr addrspace(4) %pvx, align 16, !invariant.load !0
  %rowo = mul i32 %qy, %pw
  %idx = add i32 %rowo, %qx
  %byteo = shl i32 %idx, 2
  %rgba = call i32 @llvm.amdgcn.raw.buffer.load.i32(<4 x i32> %vpix, i32 %byteo, i32 0, i32 0)
  %a8 = lshr i32 %rgba, 24
  %visible = icmp ne i32 %a8, 0
  br i1 %visible, label %draw, label %done

draw:
  %r8 = and i32 %rgba, 255
  %gsh = lshr i32 %rgba, 8
  %g8 = and i32 %gsh, 255
  %bsh = lshr i32 %rgba, 16
  %b8 = and i32 %bsh, 255
  %rf = uitofp i32 %r8 to float
  %gf = uitofp i32 %g8 to float
  %bf = uitofp i32 %b8 to float
  %af = uitofp i32 %a8 to float
  %r = fmul float %rf, 0x3F70101020000000
  %g = fmul float %gf, 0x3F70101020000000
  %b = fmul float %bf, 0x3F70101020000000
  %a = fmul float %af, 0x3F70101020000000
  %x0 = and i32 %xy, 65535
  %y0 = lshr i32 %xy, 16
  %x = add i32 %x0, %qx
  %y = add i32 %y0, %qy
  %ptc = getelementptr i8, ptr addrspace(4) %tbl, i64 32
  %tc = load <8 x i32>, ptr addrspace(4) %ptc, align 32, !invariant.load !0
  %cc0 = call <4 x float> @llvm.amdgcn.image.load.2d.v4f32.i32(i32 15, i32 %x, i32 %y, <8 x i32> %tc, i32 0, i32 0)
  %dr = extractelement <4 x float> %cc0, i32 0
  %dg = extractelement <4 x float> %cc0, i32 1
  %db = extractelement <4 x float> %cc0, i32 2
  %da = extractelement <4 x float> %cc0, i32 3
  %rd = fsub float %b, %dr
  %gd = fsub float %g, %dg
  %bd = fsub float %r, %db
  %rm = fmul float %rd, %a
  %gm = fmul float %gd, %a
  %bm = fmul float %bd, %a
  %ro = fadd float %dr, %rm
  %go = fadd float %dg, %gm
  %bo = fadd float %db, %bm
  %v0 = insertelement <4 x float> undef, float %ro, i32 0
  %v1 = insertelement <4 x float> %v0, float %go, i32 1
  %v2 = insertelement <4 x float> %v1, float %bo, i32 2
  %cc = insertelement <4 x float> %v2, float %da, i32 3
  call void @llvm.amdgcn.image.store.2d.v4f32.i32(<4 x float> %cc, i32 15, i32 %x, i32 %y, <8 x i32> %tc, i32 0, i32 0)
  br label %done

done:
  ret void
}

attributes #0 = { "amdgpu-flat-work-group-size"="64,64" }
!0 = !{}
